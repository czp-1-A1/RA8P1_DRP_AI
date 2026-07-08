#!/usr/bin/env python3
import argparse
import struct


def write_bmp(path, width, height, rgb):
    row_bytes = width * 3
    stride = (row_bytes + 3) & ~3
    padding = b"\x00" * (stride - row_bytes)
    pixel_bytes = stride * height
    file_size = 14 + 40 + pixel_bytes

    with open(path, "wb") as f:
        f.write(b"BM")
        f.write(struct.pack("<IHHI", file_size, 0, 0, 14 + 40))
        f.write(struct.pack("<IiiHHIIiiII",
                            40, width, height, 1, 24, 0, pixel_bytes,
                            0, 0, 0, 0))

        for y in range(height - 1, -1, -1):
            row_start = y * width * 3
            row = bytearray()
            for x in range(width):
                r = rgb[row_start + x * 3 + 0]
                g = rgb[row_start + x * 3 + 1]
                b = rgb[row_start + x * 3 + 2]
                row.extend((b, g, r))
            f.write(row)
            f.write(padding)


def main():
    parser = argparse.ArgumentParser(description="Convert a 1-byte-per-pixel tongue mask dump to BMP.")
    parser.add_argument("input", help="raw mask dump")
    parser.add_argument("output", help="output BMP path")
    parser.add_argument("--width", type=int, default=800)
    parser.add_argument("--height", type=int, default=600)
    args = parser.parse_args()

    expected = args.width * args.height
    with open(args.input, "rb") as f:
        raw = f.read()

    if len(raw) < expected:
        raise SystemExit(f"input too small: got {len(raw)} bytes, need {expected}")
    if len(raw) > expected:
        raw = raw[:expected]

    rgb = bytearray(args.width * args.height * 3)
    for i, value in enumerate(raw):
        out = i * 3
        color = 255 if value else 0
        rgb[out + 0] = color
        rgb[out + 1] = color
        rgb[out + 2] = color

    write_bmp(args.output, args.width, args.height, rgb)
    print(f"wrote {args.output} ({args.width}x{args.height})")


if __name__ == "__main__":
    main()
