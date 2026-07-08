from __future__ import annotations

import argparse
import json
import random
from pathlib import Path

import numpy as np
import tensorflow as tf
from PIL import Image


HEAD_ORDER = ["tai", "zhi", "coating", "fissure", "toothmark"]
HEAD_SIZES = {"tai": 3, "zhi": 3, "coating": 2, "fissure": 2, "toothmark": 2}
IMAGE_SIZE = (256, 256)


def parse_args() -> argparse.Namespace:
    default_model_dir = Path(
        r"D:\RA8P1\ai\application_examples\tongueexpert_seg_dataset"
        r"\classifier_output_ethosu_F2_mnv2_a075_256"
    )
    parser = argparse.ArgumentParser(
        description="Wrap the 5-output tongue Keras model as one 12-value output and export INT8 TFLite."
    )
    parser.add_argument("--model-dir", type=Path, default=default_model_dir)
    parser.add_argument("--source", default="best.keras")
    parser.add_argument("--calibration-dir", type=Path, default=None)
    parser.add_argument("--calibration-samples", type=int, default=200)
    parser.add_argument("--compare-samples", type=int, default=50)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--output-keras", type=Path, default=None)
    parser.add_argument("--output-tflite", type=Path, default=None)
    parser.add_argument("--info-json", type=Path, default=None)
    return parser.parse_args()


def image_paths(calibration_dir: Path, seed: int, limit: int) -> list[Path]:
    paths = []
    for pattern in ("*.png", "*.jpg", "*.jpeg", "*.bmp"):
        paths.extend(calibration_dir.glob(pattern))
    paths = sorted(paths)
    if not paths:
        raise FileNotFoundError(f"No calibration images found in {calibration_dir}")
    rng = random.Random(seed)
    rng.shuffle(paths)
    return paths[: min(limit, len(paths))]


def load_image(path: Path) -> np.ndarray:
    image = Image.open(path).convert("RGB").resize(IMAGE_SIZE, Image.Resampling.BILINEAR)
    return np.asarray(image, dtype=np.float32) / 255.0


def representative_dataset(paths: list[Path]):
    def generator():
        for path in paths:
            yield [np.expand_dims(load_image(path), axis=0)]

    return generator


def build_concat_model(source_model: tf.keras.Model) -> tf.keras.Model:
    outputs_by_name = dict(zip(source_model.output_names, source_model.outputs))
    missing = [head for head in HEAD_ORDER if head not in outputs_by_name]
    if missing:
        raise RuntimeError(
            f"Missing expected output heads: {missing}; model outputs are {list(outputs_by_name)}"
        )

    ordered_outputs = []
    for head in HEAD_ORDER:
        output = outputs_by_name[head]
        if output.shape[-1] != HEAD_SIZES[head]:
            raise RuntimeError(f"{head} output width is {output.shape[-1]}, expected {HEAD_SIZES[head]}")
        ordered_outputs.append(output)

    merged = tf.keras.layers.Concatenate(axis=-1, name="tongue_output_12")(ordered_outputs)
    return tf.keras.Model(source_model.inputs, merged, name="tongue_classifier_concat12")


def quantize_image_for_tflite(image: np.ndarray, input_detail: dict) -> np.ndarray:
    dtype = input_detail["dtype"]
    if np.issubdtype(dtype, np.floating):
        return np.expand_dims(image, axis=0).astype(dtype)

    scale, zero_point = input_detail["quantization"]
    if scale == 0:
        raise RuntimeError("Input quantization scale is 0")
    quantized = np.round((np.expand_dims(image, axis=0) / scale) + zero_point)
    info = np.iinfo(dtype)
    return np.clip(quantized, info.min, info.max).astype(dtype)


def run_tflite(interpreter: tf.lite.Interpreter, image: np.ndarray) -> list[np.ndarray]:
    input_detail = interpreter.get_input_details()[0]
    interpreter.set_tensor(input_detail["index"], quantize_image_for_tflite(image, input_detail))
    interpreter.invoke()
    return [interpreter.get_tensor(detail["index"]) for detail in interpreter.get_output_details()]


def compare_old_new_tflite(model_dir: Path, new_tflite: Path, paths: list[Path]) -> dict:
    old_tflite = model_dir / "tongue_classifier_int8.tflite"
    metrics_path = model_dir / "metrics.json"
    if not old_tflite.exists() or not metrics_path.exists():
        return {"skipped": "old TFLite or metrics.json not found"}

    metrics = json.loads(metrics_path.read_text(encoding="utf-8"))
    old_output_heads = [item["head"] for item in metrics["tflite"]["outputs"]]
    old_interpreter = tf.lite.Interpreter(model_path=str(old_tflite))
    new_interpreter = tf.lite.Interpreter(model_path=str(new_tflite))
    old_interpreter.allocate_tensors()
    new_interpreter.allocate_tensors()

    offsets = {}
    offset = 0
    for head in HEAD_ORDER:
        offsets[head] = (offset, offset + HEAD_SIZES[head])
        offset += HEAD_SIZES[head]

    mismatches = {head: 0 for head in HEAD_ORDER}
    checked = 0
    for path in paths:
        image = load_image(path)
        old_outputs = run_tflite(old_interpreter, image)
        new_output = run_tflite(new_interpreter, image)[0][0]
        old_by_head = dict(zip(old_output_heads, old_outputs))
        for head in HEAD_ORDER:
            start, end = offsets[head]
            old_argmax = int(np.argmax(old_by_head[head][0]))
            new_argmax = int(np.argmax(new_output[start:end]))
            if old_argmax != new_argmax:
                mismatches[head] += 1
        checked += 1

    return {"checked": checked, "mismatches": mismatches}


def main() -> None:
    args = parse_args()
    model_dir = args.model_dir
    source_path = model_dir / args.source
    if args.calibration_dir is None:
        args.calibration_dir = model_dir.parent / "classifier_crops_256" / "train" / "images"
    if args.output_keras is None:
        args.output_keras = model_dir / "tongue_classifier_concat12.keras"
    if args.output_tflite is None:
        args.output_tflite = model_dir / "tongue_classifier_int8_concat12.tflite"
    if args.info_json is None:
        args.info_json = model_dir / "tongue_classifier_int8_concat12_info.json"

    if not source_path.exists():
        raise FileNotFoundError(source_path)
    if not args.calibration_dir.exists():
        raise FileNotFoundError(args.calibration_dir)

    source_model = tf.keras.models.load_model(source_path, compile=False, safe_mode=False)
    if tuple(source_model.input_shape[1:]) != (IMAGE_SIZE[1], IMAGE_SIZE[0], 3):
        raise RuntimeError(f"Unexpected input shape: {source_model.input_shape}")

    concat_model = build_concat_model(source_model)
    concat_model.save(args.output_keras)

    calibration_paths = image_paths(args.calibration_dir, args.seed, args.calibration_samples)
    converter = tf.lite.TFLiteConverter.from_keras_model(concat_model)
    converter.optimizations = [tf.lite.Optimize.DEFAULT]
    converter.representative_dataset = representative_dataset(calibration_paths)
    converter.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    converter.inference_input_type = tf.uint8
    converter.inference_output_type = tf.uint8
    args.output_tflite.write_bytes(converter.convert())

    interpreter = tf.lite.Interpreter(model_path=str(args.output_tflite))
    interpreter.allocate_tensors()
    input_details = interpreter.get_input_details()
    output_details = interpreter.get_output_details()
    if len(input_details) != 1:
        raise RuntimeError(f"Expected 1 input, got {len(input_details)}")
    if len(output_details) != 1:
        raise RuntimeError(f"Expected 1 output, got {len(output_details)}")
    if output_details[0]["shape"].tolist()[-1] != 12:
        raise RuntimeError(f"Expected output width 12, got {output_details[0]['shape']}")

    compare_paths = image_paths(args.calibration_dir, args.seed + 1, args.compare_samples)
    compare = compare_old_new_tflite(model_dir, args.output_tflite, compare_paths)

    info = {
        "source_model": str(source_path),
        "output_keras": str(args.output_keras),
        "output_tflite": str(args.output_tflite),
        "head_order": HEAD_ORDER,
        "head_sizes": HEAD_SIZES,
        "calibration_dir": str(args.calibration_dir),
        "calibration_samples": len(calibration_paths),
        "input": {
            "name": input_details[0]["name"],
            "shape": input_details[0]["shape"].tolist(),
            "dtype": str(input_details[0]["dtype"]),
            "quantization": tuple(float(x) for x in input_details[0]["quantization"]),
        },
        "output": {
            "name": output_details[0]["name"],
            "shape": output_details[0]["shape"].tolist(),
            "dtype": str(output_details[0]["dtype"]),
            "quantization": tuple(float(x) for x in output_details[0]["quantization"]),
        },
        "old_new_tflite_compare": compare,
    }
    args.info_json.write_text(json.dumps(info, ensure_ascii=False, indent=2), encoding="utf-8")

    print(f"wrote keras:  {args.output_keras}")
    print(f"wrote tflite: {args.output_tflite}")
    print(f"wrote info:   {args.info_json}")
    print(json.dumps(compare, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
