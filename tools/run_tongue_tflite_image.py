#!/usr/bin/env python3
import argparse
import json
import os
import warnings
from pathlib import Path

import numpy as np
from PIL import Image

os.environ.setdefault("TF_CPP_MIN_LOG_LEVEL", "3")
os.environ.setdefault("TF_ENABLE_ONEDNN_OPTS", "0")
warnings.filterwarnings("ignore", message=".*tf.lite.Interpreter is deprecated.*")


DEFAULT_MODEL = Path(
    r"D:\RA8P1\ai\application_examples\tongueexpert_seg_dataset"
    r"\classifier_output_ethosu_F2_mnv2_a075_256"
    r"\tongue_classifier_int8_logits12.tflite"
)
DEFAULT_LABEL_MAP = DEFAULT_MODEL.with_name("label_map.json")
DEFAULT_INFO = DEFAULT_MODEL.with_name("tongue_classifier_int8_logits12_info.json")


FALLBACK_HEAD_ORDER = ["tai", "zhi", "coating", "fissure", "toothmark"]
FALLBACK_HEAD_SIZES = {
    "tai": 3,
    "zhi": 3,
    "coating": 2,
    "fissure": 2,
    "toothmark": 2,
}


def load_interpreter(model_path: Path):
    try:
        from tensorflow.lite.python.interpreter import Interpreter
    except Exception:
        try:
            from tflite_runtime.interpreter import Interpreter
        except Exception as exc:
            raise RuntimeError(
                "No TFLite interpreter found. Install tensorflow or tflite_runtime."
            ) from exc

    interpreter = Interpreter(model_path=str(model_path))
    interpreter.allocate_tensors()
    return interpreter


def load_model_metadata(info_path: Path):
    if not info_path.exists():
        return FALLBACK_HEAD_ORDER, FALLBACK_HEAD_SIZES

    info = json.loads(info_path.read_text(encoding="utf-8"))
    head_order = info.get("head_order") or FALLBACK_HEAD_ORDER
    head_sizes = info.get("head_sizes") or FALLBACK_HEAD_SIZES
    return head_order, {name: int(head_sizes[name]) for name in head_order}


def load_label_map(label_map_path: Path):
    if not label_map_path.exists():
        return {}
    raw = json.loads(label_map_path.read_text(encoding="utf-8"))
    return {
        head: {int(idx): label for idx, label in labels.items()}
        for head, labels in raw.items()
    }


def prepare_image(image_path: Path, width: int, height: int, resize_mode: str):
    image = Image.open(image_path).convert("RGB")
    if resize_mode == "center-crop":
        w, h = image.size
        side = min(w, h)
        left = (w - side) // 2
        top = (h - side) // 2
        image = image.crop((left, top, left + side, top + side))

    image = image.resize((width, height), Image.Resampling.BILINEAR)
    return np.asarray(image, dtype=np.uint8)


def dequantize(values, detail):
    scale, zero_point = detail.get("quantization", (0.0, 0))
    if not scale:
        return values.astype(np.float32)
    return (values.astype(np.float32) - float(zero_point)) * float(scale)


def main():
    parser = argparse.ArgumentParser(
        description="Run the RA8P1 tongue logits12 TFLite classifier on one image."
    )
    parser.add_argument("image", type=Path, help="Input image path.")
    parser.add_argument("--model", type=Path, default=DEFAULT_MODEL)
    parser.add_argument("--label-map", type=Path, default=DEFAULT_LABEL_MAP)
    parser.add_argument("--info", type=Path, default=DEFAULT_INFO)
    parser.add_argument(
        "--resize-mode",
        choices=("stretch", "center-crop"),
        default="stretch",
        help="Use stretch for already-cropped tongue images; center-crop can be tried for full photos.",
    )
    args = parser.parse_args()

    if not args.image.exists():
        raise FileNotFoundError(args.image)
    if not args.model.exists():
        raise FileNotFoundError(args.model)

    head_order, head_sizes = load_model_metadata(args.info)
    label_map = load_label_map(args.label_map)

    interpreter = load_interpreter(args.model)
    input_detail = interpreter.get_input_details()[0]
    output_detail = interpreter.get_output_details()[0]

    _, height, width, channels = input_detail["shape"]
    if channels != 3:
        raise ValueError(f"Expected 3-channel input, got shape {input_detail['shape']}")

    image_u8 = prepare_image(args.image, int(width), int(height), args.resize_mode)
    input_tensor = np.expand_dims(image_u8, axis=0)
    if input_detail["dtype"] != np.uint8:
        raise ValueError(f"Expected uint8 model input, got {input_detail['dtype']}")

    interpreter.set_tensor(input_detail["index"], input_tensor)
    interpreter.invoke()

    raw_output = interpreter.get_tensor(output_detail["index"])[0]
    float_output = dequantize(raw_output, output_detail)

    print(f"image: {args.image}")
    print(f"model: {args.model}")
    print(f"resize_mode: {args.resize_mode}")
    print(f"input: {tuple(input_tensor.shape)} {input_tensor.dtype}")
    print(f"output_raw_u8: {raw_output.tolist()}")
    print("note: logits are not probabilities; board firmware uses argmax per segment.")

    offset = 0
    for head in head_order:
        size = head_sizes[head]
        raw_segment = raw_output[offset : offset + size]
        logit_segment = float_output[offset : offset + size]
        pred = int(np.argmax(raw_segment))
        label = label_map.get(head, {}).get(pred, str(pred))
        raw_pairs = ", ".join(f"{i}:{int(v)}" for i, v in enumerate(raw_segment))
        logit_pairs = ", ".join(f"{i}:{float(v):.4f}" for i, v in enumerate(logit_segment))
        print(f"{head}: class={pred} label={label}")
        print(f"  raw:   {raw_pairs}")
        print(f"  logits:{logit_pairs}")
        offset += size


if __name__ == "__main__":
    main()
