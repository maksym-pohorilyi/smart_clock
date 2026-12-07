"""Генерує шрифти для TFT_eSPI (формат .vlw у вигляді C-масивів) з файлів Rubik.

Запуск:
    pip install freetype-py
    npm pack @fontsource/rubik && tar xzf fontsource-rubik-*.tgz
    python tools/make_vlw.py package/files include/fonts

Generate TFT_eSPI smooth-font (.vlw) C arrays from Rubik woff files.

VLW layout (big-endian int32):
  header: glyphCount, version, fontSize, 0, ascent, descent
  per glyph: unicode, height, width, xAdvance, dY(top above baseline), dX(left), 0
  then 8-bit alpha bitmaps for every glyph, in the same order.
"""
import struct
import sys
import freetype

PKG = (sys.argv[1].rstrip("/") + "/") if len(sys.argv) > 2 else "package/files/"


def faces(weight):
    return [freetype.Face(PKG + f"rubik-latin-{weight}-normal.woff"),
            freetype.Face(PKG + f"rubik-cyrillic-{weight}-normal.woff")]


def build(weight, size, chars, name):
    fs = faces(weight)
    for f in fs:
        f.set_pixel_sizes(0, size)
    glyphs = []
    for cp in sorted(set(ord(c) for c in chars)):
        face = next((f for f in fs if f.get_char_index(cp)), None)
        if face is None:
            sys.exit(f"{name}: no glyph for U+{cp:04X}")
        face.load_char(chr(cp), freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_LIGHT)
        g = face.glyph
        bm = g.bitmap
        rows = []
        for y in range(bm.rows):
            rows.append(bytes(bm.buffer[y * bm.pitch: y * bm.pitch + bm.width]))
        glyphs.append(dict(cp=cp, h=bm.rows, w=bm.width, adv=(g.advance.x + 32) >> 6,
                           dy=g.bitmap_top, dx=g.bitmap_left, data=b"".join(rows)))

    def metric(ch, key):
        return next((gl[key] for gl in glyphs if gl["cp"] == ord(ch)), None)

    m = fs[0].size
    ascent = metric("d", "dy") or (m.ascender >> 6)
    p_h, p_dy = metric("p", "h"), metric("p", "dy")
    descent = (p_h - p_dy) if p_h is not None else -(m.descender >> 6)

    out = struct.pack(">6i", len(glyphs), 11, size, 0, ascent, descent)
    for gl in glyphs:
        out += struct.pack(">7i", gl["cp"], gl["h"], gl["w"], gl["adv"], gl["dy"], gl["dx"], 0)
    for gl in glyphs:
        out += gl["data"]

    # Висота великої літери (або цифри) над базовою лінією — для точного центрування по вертикалі
    cap = metric("Н", "dy") or metric("0", "dy") or ascent
    lines = [f"// Rubik {weight}, {size}px, {len(glyphs)} glyphs — згенеровано make_vlw.py",
             "#pragma once", "#include <pgmspace.h>",
             f"#define {name}_CAP {cap}   // висота великої літери/цифри, px",
             f"const uint8_t {name}[] PROGMEM = {{"]
    for i in range(0, len(out), 24):
        lines.append("  " + ",".join(f"0x{b:02X}" for b in out[i:i + 24]) + ",")
    lines.append("};")
    return "\n".join(lines) + "\n", len(out)


ASCII = "".join(chr(c) for c in range(0x20, 0x7F))
UKR = "АБВГҐДЕЄЖЗИІЇЙКЛМНОПРСТУФХЦЧШЩЬЮЯабвгґдеєжзиіїйклмнопрстуфхцчшщьюяʼ’"
EXTRA = "°−–—…«»·"
TEXT = ASCII + UKR + EXTRA

if __name__ == "__main__":
    outdir = sys.argv[2] if len(sys.argv) > 2 else "include/fonts"
    import os; os.makedirs(outdir, exist_ok=True)
    jobs = [
        ("700", 66, "0123456789:-", "FontClock"),   # великий час
        ("500", 17, TEXT, "FontUI"),                 # дата, підписи
        ("500", 13, TEXT, "FontSmall"),              # статус-бар, підписи
        ("500", 13, "0123456789:%", "FontTiny"),     # години й відсотки в прогнозі
        ("700", 26, "0123456789+−°", "FontTemp"),    # температура "Зараз"
        ("700", 17, "0123456789+−°…% ", "FontNum"),  # температури в прогнозі
        ("700", 26, TEXT, "FontBig"),                # повноекранне сповіщення про тривогу
    ]
    for weight, size, chars, name in jobs:
        src, n = build(weight, size, chars, name)
        open(f"{outdir}/{name}.h", "w").write(src)
        print(f"{name}: {n} bytes")
