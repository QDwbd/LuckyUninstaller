import struct
import sys
import zlib


def pixel(x, y):
    # x, y in 0..1. Green rounded square, white trash bin.
    r = 0.18
    cx = min(max(x, r), 1 - r)
    cy = min(max(y, r), 1 - r)
    if (x - cx) ** 2 + (y - cy) ** 2 > r * r:
        return (0, 0, 0, 0)
    green = (34, 160, 90, 255)
    white = (255, 255, 255, 255)
    # Lid bar and handle.
    if 0.24 <= x <= 0.76 and 0.26 <= y <= 0.33:
        return white
    if 0.42 <= x <= 0.58 and 0.18 <= y <= 0.26:
        return white
    # Bin body, slightly tapered.
    top, bottom = 0.38, 0.82
    if top <= y <= bottom:
        t = (y - top) / (bottom - top)
        left = 0.30 + 0.04 * t
        right = 0.70 - 0.04 * t
        if left <= x <= right:
            # Vertical slots cut out in green.
            for sx in (0.42, 0.50, 0.58):
                if abs(x - sx) < 0.022 and 0.46 <= y <= 0.74:
                    return green
            return white
    return green


def render(size):
    ss = 4
    rows = []
    for yy in range(size):
        row = bytearray()
        row.append(0)
        for xx in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    p = pixel((xx + (sx + 0.5) / ss) / size,
                              (yy + (sy + 0.5) / ss) / size)
                    a = p[3] / 255.0
                    acc[0] += p[0] * a
                    acc[1] += p[1] * a
                    acc[2] += p[2] * a
                    acc[3] += p[3]
            n = ss * ss
            alpha = acc[3] / n
            if alpha > 0:
                row += bytes((min(255, round(acc[0] / n * 255 / alpha)),
                              min(255, round(acc[1] / n * 255 / alpha)),
                              min(255, round(acc[2] / n * 255 / alpha)),
                              round(alpha)))
            else:
                row += b"\x00\x00\x00\x00"
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else "app.ico"
    sizes = [16, 24, 32, 48, 64, 128, 256]
    images = [render(s) for s in sizes]
    header = struct.pack("<HHH", 0, 1, len(sizes))
    offset = len(header) + 16 * len(sizes)
    entries = b""
    for size, img in zip(sizes, images):
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0,
                               1, 32, len(img), offset)
        offset += len(img)
    with open(out_path, "wb") as f:
        f.write(header + entries + b"".join(images))


if __name__ == "__main__":
    main()
