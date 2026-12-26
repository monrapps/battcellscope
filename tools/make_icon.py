"""Gera res/battinfo.ico: uma bateria de quatro células, verde sobre preto.

Uso: python tools/make_icon.py
"""
import struct
import zlib
from pathlib import Path

GREEN, DIM, BLACK, CLEAR = (0, 255, 65, 255), (0, 90, 30, 255), (0, 0, 0, 255), (0, 0, 0, 0)
GRID = 16


def pixel(x, y):
    """Cor da célula (x, y) numa grade de 16 x 16."""
    if (x in (0, 15)) and (y in (0, 15)):
        return CLEAR
    if 6 <= x <= 9 and y == 1:
        return GREEN
    if 3 <= x <= 12 and 2 <= y <= 14:
        if x in (3, 12) or y in (2, 14):
            return GREEN
        if x in (4, 11) or y in (3, 13) or (y - 3) % 3 == 0:
            return BLACK
        return DIM if y < 6 else GREEN
    return BLACK


def png(size):
    rows = b"".join(
        b"\0" + b"".join(bytes(pixel(x * GRID // size, y * GRID // size)) for x in range(size)) for y in range(size)
    )

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")


def main():
    sizes = (16, 32, 48, 64, 128, 256)
    images = [png(s) for s in sizes]
    offset = 6 + 16 * len(sizes)
    out = struct.pack("<HHH", 0, 1, len(sizes))
    for size, image in zip(sizes, images):
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(image), offset)
        offset += len(image)
    target = Path(__file__).resolve().parent.parent / "res" / "battinfo.ico"
    target.write_bytes(out + b"".join(images))
    print(target, target.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
