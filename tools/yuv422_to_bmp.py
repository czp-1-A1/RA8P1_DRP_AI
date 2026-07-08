#!/usr/bin/env python3
import argparse
import struct


def clamp_u8(value):
    if value < 0:
        return 0
    if value > 255:
        return 255
    return value


def yuv_to_rgb(y, u, v):
    c = y - 16
    d = u - 128
    e = v - 128
    if c < 0:
        c = 0

    r = clamp_u8((298 * c + 409 * e + 128) >> 8)
    g = clamp_u8((298 * c - 100 * d - 208 * e + 128) >> 8)
    b = clamp_u8((298 * c + 516 * d + 128) >> 8)
    return r, g, b


def decode_pair(pair, order):
    a, b, c, d = pair
    if order == "uyvy":
        return (b, a, c), (d, a, c)
    if order == "yuyv":
        return (a, b, d), (c, b, d)
    if order == "yvyu":
        return (a, d, b), (c, d, b)
    if order == "vyuy":
        return (b, c, a), (d, c, a)
    raise ValueError(f"unsupported YUV422 order: {order}")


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
    parser = argparse.ArgumentParser(description="Convert RA8P1 CEU YUV422 frame dump to BMP.")
    parser.add_argument("input", help="raw YUV422 frame dump")
    parser.add_argument("output", help="output BMP path")
    parser.add_argument("--width", type=int, default=800)
    parser.add_argument("--height", type=int, default=600)
    parser.add_argument("--order", choices=("uyvy", "yuyv", "yvyu", "vyuy"), default="vyuy")
    args = parser.parse_args()

    expected = args.width * args.height * 2
    with open(args.input, "rb") as f:
        raw = f.read()

    if len(raw) < expected:
        raise SystemExit(f"input too small: got {len(raw)} bytes, need {expected}")
    if len(raw) > expected:
        raw = raw[:expected]

    rgb = bytearray(args.width * args.height * 3)
    out = 0
    for i in range(0, expected, 4):
        p0, p1 = decode_pair(raw[i:i + 4], args.order)
        for y, u, v in (p0, p1):
            r, g, b = yuv_to_rgb(y, u, v)
            rgb[out + 0] = r
            rgb[out + 1] = g
            rgb[out + 2] = b
            out += 3

    write_bmp(args.output, args.width, args.height, rgb)
    print(f"wrote {args.output} ({args.width}x{args.height}, {args.order})")


if __name__ == "__main__":
    main()
