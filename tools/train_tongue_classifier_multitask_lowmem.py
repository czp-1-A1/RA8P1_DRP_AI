"""Train a multi-task TonguExpert tongue diagnosis classifier.

Stage 2 uses original TonguExpert Raw/Mask JPG files to crop the tongue region,
then trains five 3-class heads:
    tai, zhi, coating, fissure, toothmark.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import random
import shutil
import time
from dataclasses import dataclass
from io import StringIO
from pathlib import Path
from typing import Any

import cv2
import numpy as np
import tensorflow as tf
from PIL import Image, ImageDraw, ImageFont

try:
    from tqdm import tqdm
except ImportError:  # pragma: no cover - only used when tqdm is missing.
    def tqdm(iterable, **kwargs):
        return iterable


ROOT_DIR = Path("d:/RA8P1/ai/application_examples")
DEFAULT_DATA_DIR = ROOT_DIR / "tongueexpert_seg_dataset"
DEFAULT_LABEL_FILE = (
    ROOT_DIR
    / "date_T"
    / "TonguExpertDatabase"
    / "Phenotypes"
    / "L2_Labels_Predict.txt"
)
DEFAULT_RAW_DIR = (
    ROOT_DIR
    / "date_T"
    / "TonguExpertDatabase"
    / "TongueImage"
    / "Raw"
)
DEFAULT_MASK_DIR = (
    ROOT_DIR
    / "date_T"
    / "TonguExpertDatabase"
    / "TongueImage"
    / "Mask"
)

IMAGE_SIZE = (224, 224)
HEAD_NAMES = ["tai", "zhi", "coating", "fissure", "toothmark"]
MISSING_LABEL = -1
AUTOTUNE = tf.data.AUTOTUNE
MASK_RULE = "cv2.imread(mask, cv2.IMREAD_GRAYSCALE) >= 128 is tongue"
RESAMPLE_BILINEAR = (
    Image.Resampling.BILINEAR
    if hasattr(Image, "Resampling")
    else Image.BILINEAR
)

LABEL_SPECS: dict[str, dict[str, Any]] = {
    "tai": {
        "column": "tai_label",
        "labels": ["white", "light_yellow", "yellow"],
        "nan_to": None,
    },
    "zhi": {
        "column": "zhi_label",
        "labels": ["dark", "light", "regular"],
        "nan_to": None,
    },
    "coating": {
        "column": "coating_label",
        "labels": ["greasy", "greasy_thick", "non_greasy"],
        "nan_to": None,
    },
    "fissure": {
        "column": "fissure_label",
        "labels": ["none", "light", "severe"],
        "nan_to": 0,
    },
    "toothmark": {
        "column": "tooth_mk_label",
        "labels": ["none", "light", "severe"],
        "nan_to": 0,
    },
}


@dataclass(frozen=True)
class SampleRecord:
    filename: str
    crop_path: Path
    labels: dict[str, int]
    source_weight: float = 1.0


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Train a MobileNetV2 multi-task classifier for TonguExpert diagnosis labels."
    )
    parser.add_argument("--data_dir", type=Path, default=DEFAULT_DATA_DIR)
    parser.add_argument("--label_file", type=Path, default=DEFAULT_LABEL_FILE)
    parser.add_argument("--raw_dir", type=Path, default=DEFAULT_RAW_DIR)
    parser.add_argument("--mask_dir", type=Path, default=DEFAULT_MASK_DIR)
    parser.add_argument(
        "--output_dir",
        type=Path,
        default=DEFAULT_DATA_DIR / "classifier_output",
    )
    parser.add_argument(
        "--crop_dir",
        type=Path,
        default=DEFAULT_DATA_DIR / "classifier_crops",
    )
    parser.add_argument("--epochs", type=int, default=60)
    parser.add_argument("--batch_size", type=int, default=32)
    parser.add_argument("--shuffle_buffer", type=int, default=512)
    parser.add_argument("--prefetch_buffer", type=int, default=1)
    parser.add_argument("--lr", type=float, default=1e-4)
    parser.add_argument("--dropout", type=float, default=0.3)
    parser.add_argument("--alpha", type=float, default=0.5)
    parser.add_argument("--resume_model", type=Path, default=None)
    parser.add_argument("--allow_overwrite_resume", action="store_true")
    parser.add_argument(
        "--extra_source_weight",
        type=float,
        default=1.0,
        help="Legacy shared weight for all extra sources; used when source-specific weights are not set.",
    )
    parser.add_argument(
        "--shexiang_weight",
        type=float,
        default=None,
        help="Sample-weight multiplier for SHEXIANG_* train samples. Defaults to --extra_source_weight.",
    )
    parser.add_argument(
        "--tcmtongue_weight",
        type=float,
        default=None,
        help="Sample-weight multiplier for TCMT_* train samples. Defaults to --extra_source_weight.",
    )
    parser.add_argument(
        "--weights",
        choices=["imagenet", "none"],
        default="none",
        help="Use none by default to keep the current baseline variable; pass imagenet explicitly.",
    )
    parser.add_argument(
        "--weights_path",
        type=Path,
        default=None,
        help="Optional local MobileNetV2 no_top .h5 weights file. Overrides --weights when set.",
    )
    parser.add_argument(
        "--extra_label_csv",
        type=Path,
        nargs="+",
        action="append",
        default=[],
        help="Optional extra label CSV files, e.g. shexiang_labels.csv. Can be repeated.",
    )
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--calibration_samples", type=int, default=200)
    parser.add_argument("--preview_samples", type=int, default=12)
    parser.add_argument(
        "--class_weight_mode",
        choices=["none", "balanced", "sqrt"],
        default="sqrt",
        help="Use sqrt by default to avoid over-correcting rare classes.",
    )
    parser.add_argument(
        "--max_class_weight",
        type=float,
        default=4.0,
        help="Cap per-class sample weights; only used for balanced/sqrt modes.",
    )
    parser.add_argument(
        "--rebuild_crops",
        action="store_true",
        help="Delete and rebuild classifier_crops before training.",
    )
    parser.add_argument(
        "--export_only",
        action="store_true",
        help="Skip training and reuse output_dir/best.keras for test eval and INT8 export.",
    )
    return parser.parse_args()


def set_seed(seed: int) -> None:
    random.seed(seed)
    np.random.seed(seed)
    tf.random.set_seed(seed)


def ensure_dir(path: Path) -> None:
    path.mkdir(parents=True, exist_ok=True)


def file_size_mb(path: Path) -> float:
    return path.stat().st_size / (1024.0 * 1024.0)


def is_nan_label(value: str | None) -> bool:
    if value is None:
        return True
    return value.strip().lower() in {"", "nan", "none", "na", "null"}


def label_maps_for_json() -> dict[str, dict[str, str]]:
    return {
        head: {str(index): label for index, label in enumerate(spec["labels"])}
        for head, spec in LABEL_SPECS.items()
    }


def flatten_extra_label_paths(paths: list[list[Path]]) -> list[Path]:
    return [path for group in paths for path in group]


def is_extra_source(filename: str) -> bool:
    return filename.startswith(("SHEXIANG_", "TCMT_"))


def extra_source_name(filename: str) -> str | None:
    if filename.startswith("SHEXIANG_"):
        return "shexiang"
    if filename.startswith("TCMT_"):
        return "tcmt"
    return None


def resolved_extra_source_weights(args: argparse.Namespace) -> dict[str, float]:
    return {
        "shexiang": (
            float(args.shexiang_weight)
            if args.shexiang_weight is not None
            else float(args.extra_source_weight)
        ),
        "tcmt": (
            float(args.tcmtongue_weight)
            if args.tcmtongue_weight is not None
            else float(args.extra_source_weight)
        ),
    }


def source_weight_for_filename(filename: str, source_weights: dict[str, float]) -> float:
    source_name = extra_source_name(filename)
    if source_name is None:
        return 1.0
    return source_weights[source_name]


def companion_stats_path(label_path: Path) -> Path | None:
    name = label_path.name
    if name.endswith("_labels.csv"):
        return label_path.with_name(name.replace("_labels.csv", "_stats.json"))
    return None


def strip_record_details(value: Any) -> Any:
    if isinstance(value, dict):
        return {key: strip_record_details(item) for key, item in value.items() if key != "records"}
    if isinstance(value, list):
        return [strip_record_details(item) for item in value]
    return value


def load_extra_dataset_stats(label_paths: list[Path]) -> dict[str, Any]:
    stats: dict[str, Any] = {}
    for label_path in label_paths:
        stats_path = companion_stats_path(label_path)
        if stats_path is None or not stats_path.exists():
            continue
        try:
            with stats_path.open("r", encoding="utf-8") as handle:
                stats[str(stats_path)] = strip_record_details(json.load(handle))
        except (OSError, json.JSONDecodeError) as exc:
            stats[str(stats_path)] = {"error": str(exc)}
    return stats


def parse_label_value(
    value: str,
    head: str,
    row_number: int,
    sid: str,
    allow_missing: bool,
) -> int:
    spec = LABEL_SPECS[head]
    if is_nan_label(value):
        if allow_missing:
            return MISSING_LABEL
        if spec["nan_to"] is None:
            raise ValueError(f"Unexpected NaN label for {head} at row {row_number}, SID={sid}")
        return int(spec["nan_to"])

    mapping = {label: index for index, label in enumerate(spec["labels"])}
    if value not in mapping:
        raise ValueError(f"Unknown {head} label '{value}' at row {row_number}, SID={sid}")
    return int(mapping[value])


def load_labels(label_file: Path) -> dict[str, dict[str, int]]:
    if not label_file.exists():
        raise FileNotFoundError(f"Label file not found: {label_file}")

    with label_file.open("r", encoding="utf-8-sig", newline="") as handle:
        first_line = handle.readline()
        delimiter = "\t" if "\t" in first_line else ","
        handle.seek(0)
        reader = csv.DictReader(handle, delimiter=delimiter)
        if reader.fieldnames is None or "SID" not in reader.fieldnames:
            raise ValueError(f"Label file missing SID header: {label_file}")

        required_columns = {"SID"} | {spec["column"] for spec in LABEL_SPECS.values()}
        missing_columns = required_columns - set(reader.fieldnames)
        if missing_columns:
            raise ValueError(f"Label file missing columns: {sorted(missing_columns)}")

        labels_by_filename: dict[str, dict[str, int]] = {}
        for row_number, row in enumerate(reader, start=2):
            sid = (row.get("SID") or "").strip()
            if not sid:
                raise ValueError(f"Empty SID at row {row_number}")
            filename = f"{sid}.png"
            labels: dict[str, int] = {}
            for head, spec in LABEL_SPECS.items():
                raw_value = row.get(spec["column"])
                value = "" if raw_value is None else raw_value.strip()
                labels[head] = parse_label_value(
                    value,
                    head,
                    row_number,
                    sid,
                    allow_missing=False,
                )
            labels_by_filename[filename] = labels

    return labels_by_filename


def load_extra_labels(label_files: list[Path]) -> tuple[dict[str, dict[str, int]], dict[str, Any]]:
    labels_by_filename: dict[str, dict[str, int]] = {}
    stats: dict[str, Any] = {
        "paths": [str(path) for path in label_files],
        "files": {},
        "total_rows": 0,
        "missing_by_head": {head: 0 for head in HEAD_NAMES},
        "labeled_by_head": {head: 0 for head in HEAD_NAMES},
    }
    required_columns = {"SID"} | {spec["column"] for spec in LABEL_SPECS.values()}

    for label_file in label_files:
        if not label_file.exists():
            raise FileNotFoundError(f"Extra label CSV not found: {label_file}")
        with label_file.open("r", encoding="utf-8-sig", newline="") as handle:
            first_line = handle.readline()
            delimiter = "\t" if "\t" in first_line else ","
            handle.seek(0)
            reader = csv.DictReader(handle, delimiter=delimiter)
            if reader.fieldnames is None or "SID" not in reader.fieldnames:
                raise ValueError(f"Extra label CSV missing SID header: {label_file}")
            missing_columns = required_columns - set(reader.fieldnames)
            if missing_columns:
                raise ValueError(
                    f"Extra label CSV missing columns: {sorted(missing_columns)} in {label_file}"
                )

            file_rows = 0
            for row_number, row in enumerate(reader, start=2):
                sid = (row.get("SID") or "").strip()
                if not sid:
                    raise ValueError(f"Empty SID at row {row_number} in {label_file}")
                filename = f"{sid}.png"
                if filename in labels_by_filename:
                    raise ValueError(f"Duplicate extra SID {sid} in {label_file}")

                labels: dict[str, int] = {}
                for head, spec in LABEL_SPECS.items():
                    raw_value = row.get(spec["column"])
                    value = "" if raw_value is None else raw_value.strip()
                    label = parse_label_value(
                        value,
                        head,
                        row_number,
                        sid,
                        allow_missing=True,
                    )
                    labels[head] = label
                    if label == MISSING_LABEL:
                        stats["missing_by_head"][head] += 1
                    else:
                        stats["labeled_by_head"][head] += 1
                labels_by_filename[filename] = labels
                file_rows += 1

        stats["files"][str(label_file)] = file_rows
        stats["total_rows"] += file_rows

    return labels_by_filename, stats


def split_filenames(data_dir: Path, split: str) -> list[str]:
    image_dir = data_dir / split / "images"
    if not image_dir.exists():
        raise FileNotFoundError(f"Split image directory not found: {image_dir}")
    return sorted(path.name for path in image_dir.glob("*.png"))


def validate_labels_for_splits(
    splits: dict[str, list[str]],
    labels_by_filename: dict[str, dict[str, int]],
    allow_missing_in_train: bool = False,
) -> None:
    missing = {
        split: [name for name in filenames if name not in labels_by_filename]
        for split, filenames in splits.items()
    }
    missing_total = sum(len(items) for items in missing.values())
    if missing_total:
        example = next(name for items in missing.values() for name in items)
        raise ValueError(f"{missing_total} split samples missing labels; first={example}")

    for split, filenames in splits.items():
        for filename in filenames:
            for head, label in labels_by_filename[filename].items():
                allowed = {0, 1, 2, MISSING_LABEL} if split == "train" and allow_missing_in_train else {0, 1, 2}
                if label not in allowed:
                    raise ValueError(f"Invalid label {label} for {head}: {split}/{filename}")


def find_tongue_bbox(mask_gray: np.ndarray) -> tuple[int, int, int, int, float, int]:
    mask_bin = (mask_gray >= 128).astype(np.uint8)
    contours, _ = cv2.findContours(mask_bin, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    if not contours:
        raise ValueError("empty tongue mask after threshold mask >= 128")

    contour = max(contours, key=cv2.contourArea)
    x, y, w, h = cv2.boundingRect(contour)
    if w <= 0 or h <= 0:
        raise ValueError(f"invalid bbox {(x, y, w, h)}")

    image_h, image_w = mask_gray.shape[:2]
    margin = 0.1
    pad_x = int(round(w * margin))
    pad_y = int(round(h * margin))
    x1 = max(0, x - pad_x)
    y1 = max(0, y - pad_y)
    x2 = min(image_w, x + w + pad_x)
    y2 = min(image_h, y + h + pad_y)
    crop_area = max(1, (x2 - x1) * (y2 - y1))
    tongue_pixels = int(mask_bin[y1:y2, x1:x2].sum())
    crop_tongue_coverage = tongue_pixels / float(crop_area)
    return x1, y1, x2, y2, crop_tongue_coverage, tongue_pixels


def crop_one_sample(
    filename: str,
    raw_dir: Path,
    mask_dir: Path,
    output_path: Path,
) -> dict[str, Any]:
    stem = Path(filename).stem
    raw_path = raw_dir / f"{stem}.jpg"
    mask_path = mask_dir / f"{stem}.jpg"
    if not raw_path.exists():
        raise FileNotFoundError(f"raw image not found: {raw_path}")
    if not mask_path.exists():
        raise FileNotFoundError(f"mask image not found: {mask_path}")

    image_bgr = cv2.imread(str(raw_path), cv2.IMREAD_COLOR)
    if image_bgr is None:
        raise ValueError(f"cv2 failed to read raw image: {raw_path}")
    mask_gray = cv2.imread(str(mask_path), cv2.IMREAD_GRAYSCALE)
    if mask_gray is None:
        raise ValueError(f"cv2 failed to read mask image: {mask_path}")
    if mask_gray.shape[:2] != image_bgr.shape[:2]:
        raise ValueError(
            f"raw/mask size mismatch: raw={image_bgr.shape[:2]}, mask={mask_gray.shape[:2]}"
        )

    x1, y1, x2, y2, crop_coverage, tongue_pixels = find_tongue_bbox(mask_gray)
    crop_bgr = image_bgr[y1:y2, x1:x2]
    if crop_bgr.size == 0:
        raise ValueError(f"empty crop from bbox {(x1, y1, x2, y2)}")

    resized_bgr = cv2.resize(crop_bgr, IMAGE_SIZE, interpolation=cv2.INTER_LINEAR)
    resized_rgb = cv2.cvtColor(resized_bgr, cv2.COLOR_BGR2RGB)
    Image.fromarray(resized_rgb).save(output_path)

    height, width = image_bgr.shape[:2]
    original_coverage = float((mask_gray >= 128).sum()) / float(width * height)
    return {
        "filename": filename,
        "raw_size": {"width": int(width), "height": int(height)},
        "bbox": [int(x1), int(y1), int(x2), int(y2)],
        "bbox_width": int(x2 - x1),
        "bbox_height": int(y2 - y1),
        "tongue_pixels_in_crop": int(tongue_pixels),
        "original_tongue_coverage": original_coverage,
        "crop_tongue_coverage": crop_coverage,
        "low_crop_coverage_review": bool(crop_coverage < 0.30),
    }


def generate_crop_preview(
    crop_stats: list[dict[str, Any]],
    raw_dir: Path,
    crop_dir: Path,
    preview_path: Path,
    seed: int,
    sample_count: int,
) -> None:
    if not crop_stats:
        return
    rng = random.Random(seed)
    samples = rng.sample(crop_stats, k=min(sample_count, len(crop_stats)))

    cell_w, cell_h = 224, 224
    label_h = 28
    grid = Image.new("RGB", (cell_w * 2, (cell_h + label_h) * len(samples)), "white")
    draw = ImageDraw.Draw(grid)
    font = ImageFont.load_default()

    for row, stat in enumerate(samples):
        filename = stat["filename"]
        y0 = row * (cell_h + label_h)
        raw_path = raw_dir / f"{Path(filename).stem}.jpg"
        crop_path = crop_dir / stat["split"] / "images" / filename

        raw_rgb = Image.open(raw_path).convert("RGB")
        raw_w, raw_h = raw_rgb.size
        raw_vis = raw_rgb.resize((cell_w, cell_h), RESAMPLE_BILINEAR)
        bbox = stat["bbox"]
        scale_x = cell_w / raw_w
        scale_y = cell_h / raw_h
        box = [
            int(round(bbox[0] * scale_x)),
            int(round(bbox[1] * scale_y)),
            int(round(bbox[2] * scale_x)),
            int(round(bbox[3] * scale_y)),
        ]
        raw_draw = ImageDraw.Draw(raw_vis)
        raw_draw.rectangle(box, outline=(255, 0, 0), width=3)

        crop_vis = Image.open(crop_path).convert("RGB").resize((cell_w, cell_h), RESAMPLE_BILINEAR)
        grid.paste(raw_vis, (0, y0))
        grid.paste(crop_vis, (cell_w, y0))
        caption = f"{filename}  crop coverage={stat['crop_tongue_coverage'] * 100:.1f}%"
        draw.text((6, y0 + cell_h + 7), caption, fill=(0, 0, 0), font=font)

    grid.save(preview_path)


def ensure_crop_cache(
    args: argparse.Namespace,
    splits: dict[str, list[str]],
) -> dict[str, Any]:
    crop_dir = args.crop_dir
    stats_path = crop_dir / "crop_stats.json"

    expected_count = sum(len(names) for names in splits.values())
    if args.rebuild_crops and crop_dir.exists():
        shutil.rmtree(crop_dir)

    cache_complete = False
    if stats_path.exists():
        try:
            with stats_path.open("r", encoding="utf-8") as handle:
                existing_stats = json.load(handle)
            if (
                existing_stats.get("total_samples") == expected_count
                and existing_stats.get("mask_rule") == MASK_RULE
            ):
                crop_files_ok = all(
                    (crop_dir / split / "images" / filename).exists()
                    for split, filenames in splits.items()
                    for filename in filenames
                )
                cache_complete = crop_files_ok
                if cache_complete:
                    return existing_stats
        except (OSError, json.JSONDecodeError):
            cache_complete = False

    if not cache_complete and crop_dir.exists():
        shutil.rmtree(crop_dir)
    for split in splits:
        ensure_dir(crop_dir / split / "images")

    failed_files: list[dict[str, str]] = []
    crop_records: list[dict[str, Any]] = []

    for split, filenames in splits.items():
        iterator = tqdm(filenames, desc=f"Cropping {split}", unit="img")
        for filename in iterator:
            output_path = crop_dir / split / "images" / filename
            try:
                stat = crop_one_sample(filename, args.raw_dir, args.mask_dir, output_path)
                stat["split"] = split
                crop_records.append(stat)
            except (FileNotFoundError, OSError, ValueError, cv2.error) as exc:
                failed_files.append(
                    {"split": split, "filename": filename, "reason": str(exc)}
                )
                print(f"WARNING: failed to crop {split}/{filename}: {exc}")

    coverages = np.array([item["crop_tongue_coverage"] for item in crop_records], dtype=np.float32)
    original_coverages = np.array(
        [item["original_tongue_coverage"] for item in crop_records], dtype=np.float32
    )
    low_coverage = [item["filename"] for item in crop_records if item["crop_tongue_coverage"] < 0.30]
    stats = {
        "total_samples": expected_count,
        "successful_crops": len(crop_records),
        "failed_files": failed_files,
        "mask_rule": MASK_RULE,
        "bbox_margin": 0.1,
        "output_size": {"width": IMAGE_SIZE[0], "height": IMAGE_SIZE[1]},
        "crop_tongue_coverage": {
            "min": float(coverages.min()) if coverages.size else None,
            "max": float(coverages.max()) if coverages.size else None,
            "avg": float(coverages.mean()) if coverages.size else None,
            "median": float(np.median(coverages)) if coverages.size else None,
            "below_30_percent_count": len(low_coverage),
            "below_30_percent_files": low_coverage[:200],
        },
        "original_tongue_coverage": {
            "min": float(original_coverages.min()) if original_coverages.size else None,
            "max": float(original_coverages.max()) if original_coverages.size else None,
            "avg": float(original_coverages.mean()) if original_coverages.size else None,
            "median": float(np.median(original_coverages)) if original_coverages.size else None,
        },
        "records": crop_records,
    }

    with stats_path.open("w", encoding="utf-8") as handle:
        json.dump(stats, handle, ensure_ascii=False, indent=2)

    generate_crop_preview(
        crop_records,
        args.raw_dir,
        crop_dir,
        crop_dir / "crop_preview.png",
        args.seed,
        args.preview_samples,
    )

    if failed_files:
        raise RuntimeError(f"Crop generation failed for {len(failed_files)} files; see {stats_path}")

    return stats


def make_records(
    splits: dict[str, list[str]],
    labels_by_filename: dict[str, dict[str, int]],
    crop_dir: Path,
    extra_source_weights: dict[str, float] | None = None,
) -> dict[str, list[SampleRecord]]:
    source_weights = extra_source_weights or {"shexiang": 1.0, "tcmt": 1.0}
    records: dict[str, list[SampleRecord]] = {}
    for split, filenames in splits.items():
        split_records: list[SampleRecord] = []
        for filename in filenames:
            crop_path = crop_dir / split / "images" / filename
            if not crop_path.exists():
                raise FileNotFoundError(f"Missing crop image: {crop_path}")
            split_records.append(
                SampleRecord(
                    filename=filename,
                    crop_path=crop_path,
                    labels=labels_by_filename[filename],
                    source_weight=(
                        source_weight_for_filename(filename, source_weights)
                        if split == "train" and is_extra_source(filename)
                        else 1.0
                    ),
                )
            )
        records[split] = split_records
    return records


def attach_extra_train_samples(
    splits: dict[str, list[str]],
    labels_by_filename: dict[str, dict[str, int]],
    extra_labels_by_filename: dict[str, dict[str, int]],
    crop_dir: Path,
) -> dict[str, Any]:
    extra_stats: dict[str, Any] = {
        "extra_train_samples": 0,
        "extra_crop_missing": [],
        "extra_label_csv_rows": len(extra_labels_by_filename),
        "skipped_existing_shexiang_crops_without_labels": 0,
        "skipped_existing_tcmt_crops_without_labels": 0,
    }

    extra_crop_dir = crop_dir / "train" / "images"
    existing_shexiang_crops = sorted(path.name for path in extra_crop_dir.glob("SHEXIANG_*.png"))
    existing_tcmt_crops = sorted(path.name for path in extra_crop_dir.glob("TCMT_*.png"))
    if not extra_labels_by_filename:
        if existing_shexiang_crops:
            extra_stats["skipped_existing_shexiang_crops_without_labels"] = len(existing_shexiang_crops)
            print(
                "WARNING: found "
                f"{len(existing_shexiang_crops)} SHEXIANG_*.png crops but no --extra_label_csv; "
                "they will be skipped."
            )
        if existing_tcmt_crops:
            extra_stats["skipped_existing_tcmt_crops_without_labels"] = len(existing_tcmt_crops)
            print(
                "WARNING: found "
                f"{len(existing_tcmt_crops)} TCMT_*.png crops but no --extra_label_csv; "
                "they will be skipped."
            )
        return extra_stats

    for filename in sorted(extra_labels_by_filename):
        crop_path = extra_crop_dir / filename
        if not crop_path.exists():
            extra_stats["extra_crop_missing"].append(filename)
            continue
        if filename in labels_by_filename:
            raise ValueError(f"Extra label filename collides with existing sample: {filename}")
        labels_by_filename[filename] = extra_labels_by_filename[filename]
        splits["train"].append(filename)
        extra_stats["extra_train_samples"] += 1

    if extra_stats["extra_crop_missing"]:
        example = extra_stats["extra_crop_missing"][0]
        raise FileNotFoundError(
            f"{len(extra_stats['extra_crop_missing'])} extra label rows are missing crop PNGs; "
            f"first={example}"
        )

    splits["train"] = sorted(splits["train"])
    return extra_stats


def compute_class_weights(
    records: list[SampleRecord],
    mode: str,
    max_class_weight: float,
) -> dict[str, dict[int, float]]:
    weights: dict[str, dict[int, float]] = {}
    for head in HEAD_NAMES:
        labels = np.array(
            [record.labels[head] for record in records if record.labels[head] != MISSING_LABEL],
            dtype=np.int32,
        )
        if labels.size == 0:
            weights[head] = {class_index: 1.0 for class_index in range(3)}
            continue
        counts = np.bincount(labels, minlength=3).astype(np.float32)
        total = counts.sum()
        head_weights: dict[int, float] = {}
        for class_index, count in enumerate(counts):
            balanced_weight = float(total / (3.0 * max(count, 1.0)))
            if mode == "none":
                weight = 1.0
            elif mode == "sqrt":
                weight = math.sqrt(balanced_weight)
            elif mode == "balanced":
                weight = balanced_weight
            else:
                raise ValueError(f"Unknown class_weight_mode: {mode}")
            head_weights[class_index] = float(min(weight, max_class_weight))
        weights[head] = head_weights
    return weights


def load_image_tf(path: tf.Tensor) -> tf.Tensor:
    image_bytes = tf.io.read_file(path)
    image = tf.io.decode_png(image_bytes, channels=3)
    image = tf.image.convert_image_dtype(image, tf.float32)
    image = tf.ensure_shape(image, [IMAGE_SIZE[1], IMAGE_SIZE[0], 3])
    return image


def build_augmentation_model(seed: int) -> tf.keras.Sequential:
    return tf.keras.Sequential(
        [
            tf.keras.layers.RandomFlip("horizontal", seed=seed),
            tf.keras.layers.RandomRotation(
                factor=15.0 / 360.0,
                fill_mode="constant",
                fill_value=0.0,
                interpolation="bilinear",
                seed=seed + 1,
            ),
            tf.keras.layers.RandomZoom(
                height_factor=(-0.1, 0.1),
                width_factor=(-0.1, 0.1),
                fill_mode="constant",
                fill_value=0.0,
                interpolation="bilinear",
                seed=seed + 2,
            ),
            tf.keras.layers.RandomTranslation(
                height_factor=0.05,
                width_factor=0.05,
                fill_mode="constant",
                fill_value=0.0,
                interpolation="bilinear",
                seed=seed + 3,
            ),
        ],
        name="classifier_augmentation",
    )


def make_dataset(
    records: list[SampleRecord],
    batch_size: int,
    training: bool,
    seed: int,
    class_weights: dict[str, dict[int, float]] | None = None,
    shuffle_buffer: int = 512,
    prefetch_buffer: int = 1,
) -> tf.data.Dataset:
    paths = [str(record.crop_path) for record in records]
    source_weights = np.array([record.source_weight for record in records], dtype=np.float32)
    labels = {
        head: np.array([record.labels[head] for record in records], dtype=np.int32)
        for head in HEAD_NAMES
    }
    dataset = tf.data.Dataset.from_tensor_slices((paths, labels, source_weights))

    augmenter = build_augmentation_model(seed) if training else None

    def parse(path: tf.Tensor, y: dict[str, tf.Tensor], source_weight: tf.Tensor):
        image = load_image_tf(path)
        if training and augmenter is not None:
            image = augmenter(tf.expand_dims(image, axis=0), training=True)[0]
            image = tf.image.random_brightness(image, max_delta=0.08)
            image = tf.image.random_contrast(image, lower=0.9, upper=1.1)
            image = tf.clip_by_value(image, 0.0, 1.0)
        if training:
            return image, y, source_weight
        return image, y

    dataset = dataset.map(parse, num_parallel_calls=AUTOTUNE)
    if training:
        dataset = dataset.shuffle(min(len(records), shuffle_buffer), seed=seed, reshuffle_each_iteration=True)
        if class_weights is None:
            raise ValueError("class_weights are required for training dataset")

        constants = {
            head: tf.constant(
                [class_weights[head][class_index] for class_index in range(3)],
                dtype=tf.float32,
            )
            for head in HEAD_NAMES
        }

        def add_sample_weights(image: tf.Tensor, y: dict[str, tf.Tensor], source_weight: tf.Tensor):
            safe_y = {
                head: tf.where(y[head] < 0, tf.zeros_like(y[head]), y[head])
                for head in HEAD_NAMES
            }
            weights = {
                head: tf.where(
                    y[head] < 0,
                    tf.zeros((), dtype=tf.float32),
                    tf.gather(constants[head], tf.cast(safe_y[head], tf.int32)) * source_weight,
                )
                for head in HEAD_NAMES
            }
            return image, safe_y, weights

        dataset = dataset.map(add_sample_weights, num_parallel_calls=AUTOTUNE)

    return dataset.batch(batch_size).prefetch(prefetch_buffer)


def resolve_weights(weights: str, weights_path: Path | None) -> str | None:
    if weights_path is not None:
        if not weights_path.exists():
            raise FileNotFoundError(f"weights_path not found: {weights_path}")
        return str(weights_path)
    return None if weights == "none" else weights


def build_classifier(
    alpha: float,
    dropout: float,
    weights: str,
    weights_path: Path | None = None,
) -> tf.keras.Model:
    inputs = tf.keras.Input(shape=(224, 224, 3), name="image")
    x = tf.keras.layers.Lambda(
        lambda image: (image * 2.0) - 1.0,
        name="mobilenetv2_preprocess",
    )(inputs)
    backbone = tf.keras.applications.MobileNetV2(
        input_tensor=x,
        include_top=False,
        weights=resolve_weights(weights, weights_path),
        alpha=alpha,
    )
    x = tf.keras.layers.GlobalAveragePooling2D(name="global_average_pool")(backbone.output)
    x = tf.keras.layers.Dense(256, use_bias=False, name="shared_dense")(x)
    x = tf.keras.layers.BatchNormalization(name="shared_bn")(x)
    x = tf.keras.layers.ReLU(name="shared_relu")(x)
    x = tf.keras.layers.Dropout(dropout, name="shared_dropout")(x)
    outputs = {
        head: tf.keras.layers.Dense(3, activation="softmax", name=head)(x)
        for head in HEAD_NAMES
    }
    return tf.keras.Model(inputs=inputs, outputs=outputs, name="tongue_classifier_multitask")


class MeanAccuracyCallback(tf.keras.callbacks.Callback):
    """Add mean_accuracy and val_mean_accuracy to epoch logs for callbacks/CSV."""

    def on_epoch_end(self, epoch: int, logs: dict[str, Any] | None = None) -> None:
        if logs is None:
            return
        train_values = [logs.get(f"{head}_accuracy") for head in HEAD_NAMES]
        val_values = [logs.get(f"val_{head}_accuracy") for head in HEAD_NAMES]
        if all(value is not None for value in train_values):
            logs["mean_accuracy"] = float(np.mean(train_values))
        if all(value is not None for value in val_values):
            logs["val_mean_accuracy"] = float(np.mean(val_values))


def predictions_by_head(predictions: Any) -> dict[str, np.ndarray]:
    if isinstance(predictions, dict):
        return predictions
    if isinstance(predictions, list) and len(predictions) == len(HEAD_NAMES):
        return {head: value for head, value in zip(HEAD_NAMES, predictions)}
    raise RuntimeError(f"Expected {len(HEAD_NAMES)} model outputs, got {type(predictions)}")


class ValidationMacroF1Callback(tf.keras.callbacks.Callback):
    """Compute macro-F1 for every validation head and expose val_mean_macro_f1."""

    def __init__(
        self,
        val_images: np.ndarray,
        val_labels: dict[str, np.ndarray],
        batch_size: int,
    ) -> None:
        super().__init__()
        self.val_images = val_images
        self.val_labels = val_labels
        self.batch_size = batch_size

    def on_epoch_end(self, epoch: int, logs: dict[str, Any] | None = None) -> None:
        if logs is None:
            return
        predictions = self.model.predict(
            self.val_images,
            batch_size=self.batch_size,
            verbose=0,
        )
        pred_by_head = predictions_by_head(predictions)
        macro_values: list[float] = []
        for head in HEAD_NAMES:
            y_true = self.val_labels[head]
            y_pred = np.argmax(pred_by_head[head], axis=1).astype(np.int32)
            matrix = confusion_matrix(y_true, y_pred)
            _, macro_f1, _ = f1_from_confusion(matrix)
            logs[f"val_{head}_macro_f1"] = macro_f1
            macro_values.append(macro_f1)
        logs["val_mean_macro_f1"] = float(np.mean(macro_values))


def compile_model(model: tf.keras.Model, lr: float) -> None:
    losses = {
        head: tf.keras.losses.SparseCategoricalCrossentropy(name=f"{head}_sparse_ce")
        for head in HEAD_NAMES
    }
    weighted_metrics = {
        head: [tf.keras.metrics.SparseCategoricalAccuracy(name="accuracy")]
        for head in HEAD_NAMES
    }
    model.compile(
        optimizer=tf.keras.optimizers.Adam(learning_rate=lr),
        loss=losses,
        weighted_metrics=weighted_metrics,
    )


def save_model_summary(model: tf.keras.Model, path: Path) -> None:
    buffer = StringIO()
    model.summary(print_fn=lambda line: buffer.write(line + "\n"))
    path.write_text(buffer.getvalue(), encoding="utf-8")


def get_best_epoch(history: tf.keras.callbacks.History) -> tuple[int, float]:
    val_values = history.history.get("val_mean_macro_f1", [])
    if not val_values:
        return len(history.history.get("loss", [])), float("nan")
    best_index = int(np.argmax(val_values))
    return best_index + 1, float(val_values[best_index])


def get_history_status(history_path: Path) -> tuple[int, int, float]:
    if not history_path.exists():
        return 0, 0, float("nan")

    with history_path.open("r", encoding="utf-8-sig", newline="") as handle:
        rows = list(csv.DictReader(handle))
    if not rows:
        return 0, 0, float("nan")

    best_epoch = 1
    best_value = float("-inf")
    for index, row in enumerate(rows, start=1):
        raw_value = row.get("val_mean_macro_f1")
        if raw_value in {None, ""}:
            continue
        value = float(raw_value)
        if value > best_value:
            best_epoch = index
            best_value = value
    if best_value == float("-inf"):
        best_value = float("nan")
    return len(rows), best_epoch, best_value


def load_all_images(records: list[SampleRecord], show_progress: bool = True) -> np.ndarray:
    images = np.empty((len(records), IMAGE_SIZE[1], IMAGE_SIZE[0], 3), dtype=np.float32)
    iterator = tqdm(records, desc="Loading eval images", unit="img") if show_progress else records
    for index, record in enumerate(iterator):
        image = Image.open(record.crop_path).convert("RGB").resize(IMAGE_SIZE, RESAMPLE_BILINEAR)
        images[index] = np.asarray(image, dtype=np.float32) / 255.0
    return images


def labels_array(records: list[SampleRecord], head: str) -> np.ndarray:
    return np.array([record.labels[head] for record in records], dtype=np.int32)


def labels_by_head_array(records: list[SampleRecord]) -> dict[str, np.ndarray]:
    return {head: labels_array(records, head) for head in HEAD_NAMES}


def count_missing_labels(records: list[SampleRecord]) -> dict[str, int]:
    return {
        head: sum(1 for record in records if record.labels[head] == MISSING_LABEL)
        for head in HEAD_NAMES
    }


def count_effective_training_labels(records: list[SampleRecord]) -> dict[str, dict[str, int]]:
    result: dict[str, dict[str, int]] = {}
    for head in HEAD_NAMES:
        result[head] = {
            "total_effective": sum(1 for record in records if record.labels[head] != MISSING_LABEL),
            "base_effective": sum(
                1
                for record in records
                if extra_source_name(record.filename) is None and record.labels[head] != MISSING_LABEL
            ),
            "shexiang_effective": sum(
                1
                for record in records
                if record.filename.startswith("SHEXIANG_") and record.labels[head] != MISSING_LABEL
            ),
            "tcmt_effective": sum(
                1
                for record in records
                if record.filename.startswith("TCMT_") and record.labels[head] != MISSING_LABEL
            ),
            "missing": sum(1 for record in records if record.labels[head] == MISSING_LABEL),
        }
    return result


def sanity_check_training_masks(dataset: tf.data.Dataset) -> dict[str, Any]:
    for _image, y_dict, sw_dict in dataset.take(1):
        result: dict[str, Any] = {}
        for head in HEAD_NAMES:
            weights = sw_dict[head].numpy()
            labels = y_dict[head].numpy()
            masked = weights == 0
            result[head] = {
                "masked_samples": int(masked.sum()),
                "masked_safe_labels_preview": labels[masked][:5].astype(int).tolist(),
                "nonzero_weight_min": float(weights[weights > 0].min()) if np.any(weights > 0) else None,
                "nonzero_weight_max": float(weights[weights > 0].max()) if np.any(weights > 0) else None,
            }
            if masked.any():
                print(
                    f"{head}: {int(masked.sum())} samples masked, "
                    f"labels={result[head]['masked_safe_labels_preview']}"
                )
        return result
    return {}


def confusion_matrix(y_true: np.ndarray, y_pred: np.ndarray, num_classes: int = 3) -> np.ndarray:
    matrix = np.zeros((num_classes, num_classes), dtype=np.int64)
    for true_label, pred_label in zip(y_true, y_pred):
        matrix[int(true_label), int(pred_label)] += 1
    return matrix


def f1_from_confusion(matrix: np.ndarray) -> tuple[list[float], float, list[int]]:
    per_class_f1: list[float] = []
    support: list[int] = []
    for class_index in range(matrix.shape[0]):
        tp = float(matrix[class_index, class_index])
        fp = float(matrix[:, class_index].sum() - matrix[class_index, class_index])
        fn = float(matrix[class_index, :].sum() - matrix[class_index, class_index])
        denominator = (2.0 * tp) + fp + fn
        per_class_f1.append((2.0 * tp / denominator) if denominator > 0 else 0.0)
        support.append(int(matrix[class_index, :].sum()))
    return per_class_f1, float(np.mean(per_class_f1)), support


def evaluate_classifier(
    model: tf.keras.Model,
    records: list[SampleRecord],
    batch_size: int,
) -> tuple[dict[str, Any], dict[str, np.ndarray]]:
    images = load_all_images(records)
    predictions = model.predict(images, batch_size=batch_size, verbose=1)
    pred_by_head = predictions_by_head(predictions)

    metrics: dict[str, Any] = {}
    matrices: dict[str, np.ndarray] = {}
    for head in HEAD_NAMES:
        pred_probs = pred_by_head[head]
        y_true = labels_array(records, head)
        y_pred = np.argmax(pred_probs, axis=1).astype(np.int32)
        matrix = confusion_matrix(y_true, y_pred)
        per_class_f1, macro_f1, support = f1_from_confusion(matrix)
        accuracy = float(np.mean(y_true == y_pred))
        labels = LABEL_SPECS[head]["labels"]
        metrics[head] = {
            "accuracy": accuracy,
            "macro_f1": macro_f1,
            "per_class_f1": {
                labels[class_index]: float(per_class_f1[class_index])
                for class_index in range(3)
            },
            "support": {
                labels[class_index]: int(support[class_index])
                for class_index in range(3)
            },
            "confusion_matrix": matrix.tolist(),
        }
        matrices[head] = matrix
    return metrics, matrices


def render_confusion_matrices(matrices: dict[str, np.ndarray], output_path: Path) -> None:
    cell = 64
    label_w = 90
    title_h = 34
    gap = 18
    panel_w = label_w + cell * 3
    panel_h = title_h + cell * 3 + 24
    canvas = Image.new("RGB", (panel_w * 2 + gap, panel_h * 3 + gap * 2), "white")
    draw = ImageDraw.Draw(canvas)
    font = ImageFont.load_default()

    for index, head in enumerate(HEAD_NAMES):
        matrix = matrices[head]
        row = index // 2
        col = index % 2
        x0 = col * (panel_w + gap)
        y0 = row * (panel_h + gap)
        labels = LABEL_SPECS[head]["labels"]
        max_value = max(1, int(matrix.max()))

        draw.text((x0 + 6, y0 + 8), head, fill=(0, 0, 0), font=font)
        for true_index in range(3):
            draw.text(
                (x0 + 6, y0 + title_h + true_index * cell + 24),
                labels[true_index][:12],
                fill=(0, 0, 0),
                font=font,
            )
            for pred_index in range(3):
                value = int(matrix[true_index, pred_index])
                intensity = int(255 - 205 * (value / max_value))
                color = (intensity, intensity, 255)
                px = x0 + label_w + pred_index * cell
                py = y0 + title_h + true_index * cell
                draw.rectangle([px, py, px + cell - 1, py + cell - 1], fill=color, outline=(80, 80, 80))
                draw.text((px + 20, py + 25), str(value), fill=(0, 0, 0), font=font)
        for pred_index in range(3):
            draw.text(
                (x0 + label_w + pred_index * cell + 6, y0 + title_h + cell * 3 + 4),
                labels[pred_index][:8],
                fill=(0, 0, 0),
                font=font,
            )

    canvas.save(output_path)


def representative_dataset(
    records: list[SampleRecord],
    sample_count: int,
    seed: int,
):
    rng = random.Random(seed)
    selected = rng.sample(records, k=min(sample_count, len(records)))

    def generator():
        for record in selected:
            image = Image.open(record.crop_path).convert("RGB").resize(IMAGE_SIZE, RESAMPLE_BILINEAR)
            array = np.asarray(image, dtype=np.float32) / 255.0
            yield [np.expand_dims(array, axis=0)]

    return generator


def export_int8_tflite(
    model: tf.keras.Model,
    train_records: list[SampleRecord],
    output_path: Path,
    calibration_samples: int,
    seed: int,
) -> dict[str, Any]:
    converter = tf.lite.TFLiteConverter.from_keras_model(model)
    converter.optimizations = [tf.lite.Optimize.DEFAULT]
    converter.representative_dataset = representative_dataset(train_records, calibration_samples, seed)
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    converter.inference_input_type = tf.uint8
    converter.inference_output_type = tf.uint8
    tflite_model = converter.convert()
    output_path.write_bytes(tflite_model)

    interpreter = tf.lite.Interpreter(model_path=str(output_path))
    interpreter.allocate_tensors()
    input_details = interpreter.get_input_details()
    output_details = interpreter.get_output_details()
    if len(input_details) != 1:
        raise RuntimeError(f"Expected 1 TFLite input, got {len(input_details)}")
    if len(output_details) != len(HEAD_NAMES):
        raise RuntimeError(f"Expected {len(HEAD_NAMES)} TFLite outputs, got {len(output_details)}")
    if input_details[0]["dtype"] != np.uint8:
        raise RuntimeError(f"TFLite input dtype is not uint8: {input_details[0]['dtype']}")
    for detail in output_details:
        if detail["dtype"] != np.uint8:
            raise RuntimeError(f"TFLite output dtype is not uint8: {detail['name']} {detail['dtype']}")

    input_shape = input_details[0]["shape"]
    dummy = np.zeros(input_shape, dtype=np.uint8)
    interpreter.set_tensor(input_details[0]["index"], dummy)
    interpreter.invoke()
    for detail in output_details:
        _ = interpreter.get_tensor(detail["index"])

    return {
        "input": {
            "name": input_details[0]["name"],
            "shape": input_shape.tolist(),
            "dtype": str(input_details[0]["dtype"]),
            "quantization": tuple(float(x) for x in input_details[0]["quantization"]),
        },
        "outputs": [
            {
                "name": detail["name"],
                "shape": detail["shape"].tolist(),
                "dtype": str(detail["dtype"]),
                "quantization": tuple(float(x) for x in detail["quantization"]),
            }
            for detail in output_details
        ],
        "output_count": len(output_details),
        "interpreter_check": "ok",
    }


def write_metrics_json(
    path: Path,
    args: argparse.Namespace,
    split_counts: dict[str, int],
    model: tf.keras.Model,
    best_epoch: int,
    best_val_mean_macro_f1: float,
    test_metrics: dict[str, Any],
    class_weights: dict[str, dict[int, float]],
    tflite_info: dict[str, Any],
    extra_data_info: dict[str, Any],
) -> None:
    payload = {
        "dataset": {
            "total": sum(split_counts.values()),
            "splits": split_counts,
        },
        "model": {
            "name": model.name,
            "params": int(model.count_params()),
            "alpha": args.alpha,
            "dropout": args.dropout,
            "weights": args.weights,
            "weights_path": str(args.weights_path) if args.weights_path is not None else None,
            "resume_model": str(args.resume_model) if args.resume_model is not None else None,
        },
        "training": {
            "epochs_requested": args.epochs,
            "best_epoch": best_epoch,
            "best_val_mean_macro_f1": best_val_mean_macro_f1,
            "batch_size": args.batch_size,
            "lr": args.lr,
            "seed": args.seed,
            "extra_source_weight": args.extra_source_weight,
            "shexiang_weight": (
                args.shexiang_weight
                if args.shexiang_weight is not None
                else args.extra_source_weight
            ),
            "tcmtongue_weight": (
                args.tcmtongue_weight
                if args.tcmtongue_weight is not None
                else args.extra_source_weight
            ),
            "class_weight_mode": args.class_weight_mode,
            "max_class_weight": args.max_class_weight,
            "class_weights": class_weights,
        },
        "extra_data": extra_data_info,
        "test_metrics": test_metrics,
        "tflite": tflite_info,
    }
    with path.open("w", encoding="utf-8") as handle:
        json.dump(payload, handle, ensure_ascii=False, indent=2)


def print_summary(
    split_counts: dict[str, int],
    model: tf.keras.Model,
    epochs_completed: int,
    best_epoch: int,
    test_metrics: dict[str, Any],
    best_model_path: Path,
    tflite_path: Path,
    elapsed_minutes: float,
) -> None:
    print()
    print("========================================")
    print("   Tongue Classifier Training")
    print("========================================")
    print(
        f"Dataset:                   {sum(split_counts.values())} "
        f"({split_counts['train']}/{split_counts['val']}/{split_counts['test']})"
    )
    print(f"Model params:              {model.count_params() / 1_000_000:.2f} M")
    print(f"Training epochs:           {epochs_completed}")
    print(f"Best epoch:                {best_epoch}")
    print()
    print("Test Accuracy:")
    print(f"  tai (苔色):              {test_metrics['tai']['accuracy'] * 100:.1f}%")
    print(f"  zhi (舌色):              {test_metrics['zhi']['accuracy'] * 100:.1f}%")
    print(f"  coating (苔质):          {test_metrics['coating']['accuracy'] * 100:.1f}%")
    print(f"  fissure (裂纹):          {test_metrics['fissure']['accuracy'] * 100:.1f}%")
    print(f"  toothmark (齿痕):        {test_metrics['toothmark']['accuracy'] * 100:.1f}%")
    print()
    print(f"Keras model:               best.keras ({file_size_mb(best_model_path):.1f} MB)")
    print(f"INT8 TFLite:               tongue_classifier_int8.tflite ({file_size_mb(tflite_path):.1f} MB)")
    print(f"Training time:             {elapsed_minutes:.1f} min")
    print("========================================")


def main() -> None:
    args = parse_args()
    set_seed(args.seed)
    start_time = time.time()

    ensure_dir(args.output_dir)
    label_map_path = args.output_dir / "label_map.json"
    with label_map_path.open("w", encoding="utf-8") as handle:
        json.dump(label_maps_for_json(), handle, ensure_ascii=False, indent=2)

    base_splits = {split: split_filenames(args.data_dir, split) for split in ["train", "val", "test"]}
    labels_by_filename = load_labels(args.label_file)
    validate_labels_for_splits(base_splits, labels_by_filename)

    crop_stats = ensure_crop_cache(args, base_splits)
    if crop_stats.get("failed_files"):
        raise RuntimeError(f"Cannot train with failed crops: {len(crop_stats['failed_files'])}")

    extra_label_paths = flatten_extra_label_paths(args.extra_label_csv)
    extra_labels_by_filename, extra_label_stats = load_extra_labels(extra_label_paths)
    splits = {split: list(filenames) for split, filenames in base_splits.items()}
    extra_train_stats = attach_extra_train_samples(
        splits,
        labels_by_filename,
        extra_labels_by_filename,
        args.crop_dir,
    )
    validate_labels_for_splits(
        splits,
        labels_by_filename,
        allow_missing_in_train=bool(extra_labels_by_filename),
    )
    split_counts = {split: len(filenames) for split, filenames in splits.items()}
    extra_source_weights = resolved_extra_source_weights(args)
    records = make_records(
        splits,
        labels_by_filename,
        args.crop_dir,
        extra_source_weights=extra_source_weights,
    )
    extra_data_info = {
        "extra_label_csv": [str(path) for path in extra_label_paths],
        "extra_labels": extra_label_stats,
        "extra_train": extra_train_stats,
        "base_split_counts": {split: len(filenames) for split, filenames in base_splits.items()},
        "missing_label_mask_counts": count_missing_labels(records["train"]),
        "effective_training_labels": count_effective_training_labels(records["train"]),
        "extra_dataset_stats": load_extra_dataset_stats(extra_label_paths),
        "extra_source_weight": args.extra_source_weight,
        "source_weights": {
            "shexiang": extra_source_weights["shexiang"],
            "tcmtongue": extra_source_weights["tcmt"],
            "legacy_extra_source_weight": args.extra_source_weight,
        },
    }
    class_weights = compute_class_weights(
        records["train"],
        args.class_weight_mode,
        args.max_class_weight,
    )
    best_model_path = args.output_dir / "best.keras"
    final_model_path = args.output_dir / "final.keras"
    history_path = args.output_dir / "history.csv"
    if (
        args.resume_model is not None
        and not args.export_only
        and not args.allow_overwrite_resume
        and args.resume_model.resolve() == best_model_path.resolve()
    ):
        raise ValueError(
            "resume_model points to the same output best.keras that training would overwrite. "
            "Use a separate --output_dir for fine-tuning, or pass --allow_overwrite_resume."
        )

    if args.export_only:
        if not best_model_path.exists():
            raise FileNotFoundError(f"best.keras not found: {best_model_path}")
        best_model = tf.keras.models.load_model(
            best_model_path,
            compile=False,
            safe_mode=False,
        )
        if final_model_path.exists():
            final_loaded = tf.keras.models.load_model(
                final_model_path,
                compile=False,
                safe_mode=False,
            )
            del final_loaded

        epochs_completed, best_epoch, best_val_mean_macro_f1 = get_history_status(history_path)
        test_metrics, matrices = evaluate_classifier(best_model, records["test"], args.batch_size)
        render_confusion_matrices(matrices, args.output_dir / "confusion_matrices.png")

        tflite_path = args.output_dir / "tongue_classifier_int8.tflite"
        tflite_info = export_int8_tflite(
            best_model,
            records["train"],
            tflite_path,
            args.calibration_samples,
            args.seed,
        )

        write_metrics_json(
            args.output_dir / "metrics.json",
            args,
            split_counts,
            best_model,
            best_epoch,
            best_val_mean_macro_f1,
            test_metrics,
            class_weights,
            tflite_info,
            extra_data_info,
        )
        elapsed_minutes = (time.time() - start_time) / 60.0
        print_summary(
            split_counts,
            best_model,
            epochs_completed,
            best_epoch,
            test_metrics,
            best_model_path,
            tflite_path,
            elapsed_minutes,
        )
        return

    train_ds = make_dataset(
        records["train"],
        args.batch_size,
        training=True,
        seed=args.seed,
        class_weights=class_weights,
        shuffle_buffer=args.shuffle_buffer,
        prefetch_buffer=args.prefetch_buffer,
    )
    mask_sanity = sanity_check_training_masks(train_ds)
    extra_data_info["mask_sanity_check"] = mask_sanity
    val_ds = make_dataset(
        records["val"],
        args.batch_size,
        training=False,
        seed=args.seed,
        prefetch_buffer=args.prefetch_buffer,
    )

    if args.resume_model is not None:
        if not args.resume_model.exists():
            raise FileNotFoundError(f"resume_model not found: {args.resume_model}")
        model = tf.keras.models.load_model(args.resume_model, compile=False, safe_mode=False)
    else:
        try:
            model = build_classifier(
                alpha=args.alpha,
                dropout=args.dropout,
                weights=args.weights,
                weights_path=args.weights_path,
            )
        except Exception as exc:
            if args.weights == "imagenet" and args.weights_path is None:
                raise RuntimeError(
                    "Failed to load/download ImageNet MobileNetV2 weights. "
                    "Download mobilenet_v2_weights_tf_dim_ordering_tf_kernels_0.5_224_no_top.h5 "
                    "manually and rerun with --weights_path <local .h5 path>. "
                    "Do not use --weights none for the formal classifier training unless you accept random initialization."
                ) from exc
            raise
    compile_model(model, args.lr)
    save_model_summary(model, args.output_dir / "model_summary.txt")
    val_images = load_all_images(records["val"], show_progress=False)
    val_labels = labels_by_head_array(records["val"])

    callbacks = [
        MeanAccuracyCallback(),
        ValidationMacroF1Callback(val_images, val_labels, args.batch_size),
        tf.keras.callbacks.ModelCheckpoint(
            filepath=str(best_model_path),
            monitor="val_mean_macro_f1",
            mode="max",
            save_best_only=True,
            verbose=1,
        ),
        tf.keras.callbacks.EarlyStopping(
            monitor="val_mean_macro_f1",
            mode="max",
            patience=15,
            restore_best_weights=True,
            verbose=1,
        ),
        tf.keras.callbacks.ReduceLROnPlateau(
            monitor="val_loss",
            factor=0.5,
            patience=5,
            verbose=1,
        ),
        tf.keras.callbacks.CSVLogger(str(history_path)),
    ]

    history = model.fit(
        train_ds,
        validation_data=val_ds,
        epochs=args.epochs,
        callbacks=callbacks,
        verbose=1,
    )
    model.save(final_model_path)
    best_epoch, best_val_mean_macro_f1 = get_best_epoch(history)

    if not best_model_path.exists():
        model.save(best_model_path)

    best_model = tf.keras.models.load_model(best_model_path, compile=False, safe_mode=False)
    final_loaded = tf.keras.models.load_model(final_model_path, compile=False, safe_mode=False)
    del final_loaded

    test_metrics, matrices = evaluate_classifier(best_model, records["test"], args.batch_size)
    render_confusion_matrices(matrices, args.output_dir / "confusion_matrices.png")

    tflite_path = args.output_dir / "tongue_classifier_int8.tflite"
    tflite_info = export_int8_tflite(
        best_model,
        records["train"],
        tflite_path,
        args.calibration_samples,
        args.seed,
    )

    write_metrics_json(
        args.output_dir / "metrics.json",
        args,
        split_counts,
        best_model,
        best_epoch,
        best_val_mean_macro_f1,
        test_metrics,
        class_weights,
        tflite_info,
        extra_data_info,
    )

    epochs_completed = len(history.history.get("loss", []))
    elapsed_minutes = (time.time() - start_time) / 60.0
    print_summary(
        split_counts,
        best_model,
        epochs_completed,
        best_epoch,
        test_metrics,
        best_model_path,
        tflite_path,
        elapsed_minutes,
    )


if __name__ == "__main__":
    main()
