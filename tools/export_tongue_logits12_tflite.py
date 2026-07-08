from __future__ import annotations

import argparse
import json
from pathlib import Path

import numpy as np
import tensorflow as tf

from export_tongue_concat12_tflite import (
    HEAD_ORDER,
    HEAD_SIZES,
    IMAGE_SIZE,
    compare_old_new_tflite,
    image_paths,
    representative_dataset,
)


def parse_args() -> argparse.Namespace:
    default_model_dir = Path(
        r"D:\RA8P1\ai\application_examples\tongueexpert_seg_dataset"
        r"\classifier_output_ethosu_F2_mnv2_a075_256"
    )
    parser = argparse.ArgumentParser(
        description=(
            "Export the existing 5-head Keras tongue model as one Dense(12) logits output. "
            "This avoids a post-head CONCAT op and is intended for AI Translator base-address validation."
        )
    )
    parser.add_argument("--model-dir", type=Path, default=default_model_dir)
    parser.add_argument("--source", default="best.keras")
    parser.add_argument("--calibration-dir", type=Path, default=None)
    parser.add_argument("--calibration-samples", type=int, default=1000)
    parser.add_argument("--compare-samples", type=int, default=600)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--output-keras", type=Path, default=None)
    parser.add_argument("--output-tflite", type=Path, default=None)
    parser.add_argument("--info-json", type=Path, default=None)
    return parser.parse_args()


def build_logits12_model(source_model: tf.keras.Model) -> tf.keras.Model:
    outputs_by_name = dict(zip(source_model.output_names, source_model.outputs))
    missing = [head for head in HEAD_ORDER if head not in outputs_by_name]
    if missing:
        raise RuntimeError(
            f"Missing expected output heads: {missing}; model outputs are {list(outputs_by_name)}"
        )

    shared_tensor = source_model.get_layer(HEAD_ORDER[0]).input
    kernels = []
    biases = []
    for head in HEAD_ORDER:
        layer = source_model.get_layer(head)
        if layer.output.shape[-1] != HEAD_SIZES[head]:
            raise RuntimeError(f"{head} output width is {layer.output.shape[-1]}, expected {HEAD_SIZES[head]}")
        kernel, bias = layer.get_weights()
        kernels.append(kernel)
        biases.append(bias)

    logits_layer = tf.keras.layers.Dense(sum(HEAD_SIZES.values()), activation=None, name="tongue_logits12")
    logits = logits_layer(shared_tensor)
    logits_model = tf.keras.Model(source_model.inputs, logits, name="tongue_classifier_logits12")
    logits_layer.set_weights([np.concatenate(kernels, axis=1), np.concatenate(biases, axis=0)])
    return logits_model


def main() -> None:
    args = parse_args()
    model_dir = args.model_dir
    source_path = model_dir / args.source
    if args.calibration_dir is None:
        args.calibration_dir = model_dir.parent / "classifier_crops_256" / "train" / "images"
    if args.output_keras is None:
        args.output_keras = model_dir / "tongue_classifier_logits12.keras"
    if args.output_tflite is None:
        args.output_tflite = model_dir / "tongue_classifier_int8_logits12.tflite"
    if args.info_json is None:
        args.info_json = model_dir / "tongue_classifier_int8_logits12_info.json"

    if not source_path.exists():
        raise FileNotFoundError(source_path)
    if not args.calibration_dir.exists():
        raise FileNotFoundError(args.calibration_dir)

    source_model = tf.keras.models.load_model(source_path, compile=False, safe_mode=False)
    if tuple(source_model.input_shape[1:]) != (IMAGE_SIZE[1], IMAGE_SIZE[0], 3):
        raise RuntimeError(f"Unexpected input shape: {source_model.input_shape}")

    logits_model = build_logits12_model(source_model)
    logits_model.save(args.output_keras)

    calibration_paths = image_paths(args.calibration_dir, args.seed, args.calibration_samples)
    converter = tf.lite.TFLiteConverter.from_keras_model(logits_model)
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
        "note": "Output values are logits, not softmax probabilities. Use argmax per segment.",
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
