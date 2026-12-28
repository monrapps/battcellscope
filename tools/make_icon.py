"""Gera o ícone do executável, os do pacote MSIX e as artes da página da loja.

O desenho é uma bateria de quatro células. Em 16 pixels ele é feito pixel a pixel; nos
outros tamanhos, com formas suavizadas.

Uso: python tools/make_icon.py
"""
import struct
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GREEN, DIM, PLATE = (43, 227, 106), (30, 94, 54), (14, 21, 18)
GRID = 16


def grid_pixel(x, y):
    """Cor (r, g, b, a) da célula (x, y) numa grade de 16 x 16."""
    if x in (0, 15) and y in (0, 15):
        return (0, 0, 0, 0)
    if 6 <= x <= 9 and y == 1:
        return (*GREEN, 255)
    if 3 <= x <= 12 and 2 <= y <= 14:
        if x in (3, 12) or y in (2, 14):
            return (*GREEN, 255)
        if x in (4, 11) or y in (3, 13) or (y - 3) % 3 == 0:
            return (*PLATE, 255)
        return (*(DIM if y < 6 else GREEN), 255)
    return (*PLATE, 255)


def shapes():
    """Retângulos arredondados (x0, y0, x1, y1, raio, cor), de baixo para cima, na grade de 16."""
    yield 0.25, 0.25, 15.75, 15.75, 3.4, PLATE
    yield 6.3, 1.9, 9.7, 3.6, 0.6, GREEN
    yield 3.7, 2.8, 12.3, 14.1, 1.7, GREEN
    yield 4.6, 3.7, 11.4, 13.2, 0.95, PLATE
    height, gap = 1.72, 0.45
    for i in range(4):
        top = 4.3 + i * (height + gap)
        yield 5.25, top, 10.75, top + height, 0.4, DIM if i == 0 else GREEN


def smooth(size, art=None):
    """Linhas RGBA de um quadro size x size, com o desenho em art x art no centro."""
    art = art or size
    offset, unit = (size - art) / 2, art / GRID
    boxes = [(offset + x0 * unit, offset + y0 * unit, offset + x1 * unit, offset + y1 * unit, r * unit, c)
             for x0, y0, x1, y1, r, c in shapes()]
    rows = []
    for py in range(size):
        row = bytearray(size * 4)
        cy = py + 0.5
        for x0, y0, x1, y1, radius, color in boxes:
            dy = abs(cy - (y0 + y1) / 2) - (y1 - y0) / 2 + radius
            if dy - radius > 0.5:
                continue
            for px in range(max(0, int(x0 - 1)), min(size, int(x1 + 2))):
                dx = abs(px + 0.5 - (x0 + x1) / 2) - (x1 - x0) / 2 + radius
                if dx > 0 and dy > 0:
                    distance = (dx * dx + dy * dy) ** 0.5 - radius
                else:
                    distance = max(dx, dy) - radius
                cover = min(1.0, max(0.0, 0.5 - distance))
                if cover <= 0:
                    continue
                i = px * 4
                alpha = row[i + 3] / 255
                total = cover + alpha * (1 - cover)
                for k in range(3):
                    row[i + k] = round((color[k] * cover + row[i + k] * alpha * (1 - cover)) / total)
                row[i + 3] = round(total * 255)
        rows.append(bytes(row))
    return rows


def crisp(size):
    return [b"".join(bytes(grid_pixel(x * GRID // size, y * GRID // size)) for x in range(size)) for y in range(size)]


def poster(width, height, art):
    """Arte da loja: o ícone sobre fundo opaco da cor da placa."""
    square = smooth(art)
    background = bytes((*PLATE, 255))
    left, top = (width - art) // 2, (height - art) // 2
    rows = []
    for y in range(height):
        if top <= y < top + art:
            line = bytearray(square[y - top])
            for i in range(0, len(line), 4):  # as bordas suavizadas viram a cor do fundo
                a = line[i + 3] / 255
                for k in range(3):
                    line[i + k] = round(line[i + k] * a + PLATE[k] * (1 - a))
                line[i + 3] = 255
            rows.append(background * left + bytes(line) + background * (width - art - left))
        else:
            rows.append(background * width)
    return rows


def png(rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", len(rows[0]) // 4, len(rows), 8, 6, 0, 0, 0)
    body = zlib.compress(b"".join(b"\0" + r for r in rows), 9)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", body) + chunk(b"IEND", b"")


def icon(size):
    return png(crisp(size) if size == 16 else smooth(size))


def write_ico(path):
    sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
    images = [icon(s) for s in sizes]
    offset = 6 + 16 * len(sizes)
    out = struct.pack("<HHH", 0, 1, len(sizes))
    for size, image in zip(sizes, images):
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(image), offset)
        offset += len(image)
    path.write_bytes(out + b"".join(images))


def jobs():
    assets, store = ROOT / "packaging" / "Assets", ROOT / "packaging" / "store"
    for scale in (100, 125, 150, 200, 400):
        def scaled(base):
            return (base * scale + 50) // 100

        yield assets / f"Square44x44Logo.scale-{scale}.png", "smooth", (scaled(44),)
        yield assets / f"Square150x150Logo.scale-{scale}.png", "smooth", (scaled(150), scaled(96))
        yield assets / f"StoreLogo.scale-{scale}.png", "smooth", (scaled(50),)
    for size in (16, 20, 24, 30, 32, 36, 40, 48, 60, 64, 72, 80, 96, 256):
        for form in ("", "_altform-unplated", "_altform-lightunplated"):
            yield assets / f"Square44x44Logo.targetsize-{size}{form}.png", "icon", (size,)
    yield store / "icone-300.png", "smooth", (300,)
    yield store / "caixa-1080.png", "poster", (1080, 1080, 760)
    yield store / "cartaz-720x1080.png", "poster", (720, 1080, 560)


def run(job):
    path, kind, args = job
    data = icon(*args) if kind == "icon" else png({"smooth": smooth, "poster": poster}[kind](*args))
    path.write_bytes(data)
    return path.name, len(data)


def main():
    write_ico(ROOT / "res" / "battcellscope.ico")
    work = list(jobs())
    for path, _, _ in work:
        path.parent.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as pool:
        results = list(pool.map(run, work))
    print(f"{len(results)} imagens, {sum(size for _, size in results) // 1024} KB")


if __name__ == "__main__":
    main()
