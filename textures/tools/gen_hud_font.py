#!/usr/bin/env python3
"""Generates the fonts of the game-drawn MODERN HUD (src/tron/gHudDraw.cpp):
  textures/hud_font.png         Akshar SemiBold, white on black (the coverage), 2048x1024
  src/tron/gHudFont.inc         where each character stands in it and how far it advances
  textures/hud_font_chat.png    the chat lines' faces (gHudChat.cpp): Overpass Regular, Overpass SemiBold and Akshar
                                Regular, 2048x1024
  src/tron/gHudFontChat.inc     the same for it

    python3 textures/tools/gen_hud_font.py --font "Akshar[CTRS,wght].ttf" --ui-font "Overpass[wght].ttf"

Without --ui-font only the first pair is made. Needs Pillow (with FreeType). The fonts are the variable Akshar and
Overpass of Google Fonts (https://github.com/google/fonts/tree/main/ofl/akshar, .../ofl/overpass), set to the page's
weights (contrast 0): Akshar is the page's --font-label, Overpass its --font-ui (web/page/src/styles/faces.css), so
what the game draws looks like the page. SIL Open Font License 1.1: textures/banner_font_OFL.txt goes with the first
image, textures/hud_font_chat_OFL.txt with the second.

Each face holds the characters 32..126, 161..255 and U+2212 (the minus sign; the game's text, which is Latin-1, has it
as byte 0x7f), in that order. The image is a grid of COLUMNS columns of CELL_W x CELL_H pixels, the faces one after
the other. In each cell the pen starts PEN_X pixels in and the baseline is the face's BASELINE pixels down. Never
hand-edited.

The first image also holds EXTRA, the Polish letters of the Esc menu's words (the page's Polish: OPUŚĆ GRĘ), after the
191 characters: in Akshar SemiBold, then in Akshar Regular (the menu's lanes at rest, drawn from this image and not from
the chat's, which has no free cells). The menu's text has them as the bytes 0x80..0x8F, which Latin-1 text never prints
(src/tron/gHudMenuSort.h gMenuWord). They fit in the cells the image had free: it stays 2048x1024.
"""
import argparse
import os
import struct

from PIL import Image, ImageDraw, ImageFont

CODES = list(range(32, 127)) + list(range(161, 256)) + [0x2212]
# Ą ą Ć ć Ę ę Ł ł Ń ń Ś ś Ź ź Ż ż: capital then small, as the bytes 0x80..0x8F
EXTRA = [0x104, 0x105, 0x106, 0x107, 0x118, 0x119, 0x141, 0x142, 0x143, 0x144, 0x15A, 0x15B, 0x179, 0x17A, 0x17B, 0x17C]


def table_metrics(path):
    """The font's ascent and descent as the browser takes them (OS/2 typo metrics, USE_TYPO_METRICS), in ems."""
    data = open(path, "rb").read()
    count = struct.unpack(">H", data[4:6])[0]
    tables = {}
    for i in range(count):
        tag, _, offset, length = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
        tables[tag] = data[offset:offset + length]
    em = struct.unpack(">H", tables[b"head"][18:20])[0]
    ascent, descent = struct.unpack(">hh", tables[b"OS/2"][68:72])
    return ascent / em, -descent / em


def face(path, size, weight):
    font = ImageFont.truetype(path, size)
    axes = [a["name"] for a in font.get_variation_axes()]
    font.set_variation_by_axes([weight if n == b"Weight" else 0 for n in axes])
    return font


def atlas(faces, size, cell_w, cell_h, columns, pen_x, png, inc, prefix, about, gamma=1.0, extra=()):
    """faces: (path, weight, drawn) each: measured at `weight`, drawn at `drawn`. `gamma` lifts the coverage. extra: faces
    of EXTRA after the faces' cells, set as the first face is (one face only). Writes the image and the include with the
    names PREFIX_*"""
    cells = len(CODES) * len(faces) + len(EXTRA) * len(extra)
    rows = -(-cells // columns)
    width = 1
    while width < columns * cell_w:
        width *= 2
    height = 1
    while height < rows * cell_h:
        height *= 2
    image = Image.new("L", (width, height), 0)
    draw = ImageDraw.Draw(image)
    baselines, ascents, descents, caps, advances, ems = [], [], [], [], [], []
    for f, (path, weight, drawn) in enumerate(faces):
        font = face(path, size, drawn)
        # one face alone: its advances in pixels at the em, as before; several: in thousandths of an em (the chat's
        # lines are wrapped on them, so they are kept finer)
        measure = font if len(faces) == 1 else face(path, 1000, weight)
        ascent, descent = font.getmetrics()
        inked = [chr(c) for c in CODES if chr(c).strip()]
        top = min(font.getbbox(ch)[1] for ch in inked)
        bottom = max(font.getbbox(ch)[3] for ch in inked)
        assert bottom - top <= cell_h, (path, top, bottom)
        y = (cell_h - (bottom - top)) // 2 - top
        baselines.append(y + ascent)
        ascents.append(ascent)
        descents.append(descent)
        caps.append(font.getbbox("H")[3] - font.getbbox("H")[1])
        ems.append(table_metrics(path))
        for k, c in enumerate(CODES):
            n = f * len(CODES) + k
            x0, y0 = (n % columns) * cell_w, (n // columns) * cell_h
            ch = chr(c)
            box = font.getbbox(ch)
            assert pen_x + box[0] >= 0 and pen_x + box[2] <= cell_w, (path, ch, box)
            draw.text((x0 + pen_x, y0 + y), ch, fill=255, font=font)
            advances.append(round(measure.getlength(ch)))
    # EXTRA, on the first face's baseline: the faces of one family share it
    extra_advances = []
    for e, (path, weight, drawn) in enumerate(extra):
        font = face(path, size, drawn)
        measure = face(path, size, weight)
        for k, c in enumerate(EXTRA):
            n = len(CODES) * len(faces) + e * len(EXTRA) + k
            x0, y0 = (n % columns) * cell_w, (n // columns) * cell_h
            ch = chr(c)
            box = font.getbbox(ch)
            assert pen_x + box[0] >= 0 and pen_x + box[2] <= cell_w, (path, ch, box)
            assert y + box[1] >= 0 and y + box[3] <= cell_h, (path, ch, box)
            draw.text((x0 + pen_x, y0 + y), ch, fill=255, font=font)
            extra_advances.append(round(measure.getlength(ch)))
    if gamma != 1.0:
        image = image.point(lambda v: round(255 * (v / 255.0) ** gamma))
    image.save(png, optimize=True)

    with open(inc, "w", encoding="utf-8", newline="\n") as out:
        out.write("// generated by textures/tools/gen_hud_font.py: never hand-edited\n")
        out.write("// textures/%s: %s, characters 32..126, 161..255 and U+2212 in a grid of %d columns\n"
                  % (os.path.basename(png), about, columns))
        out.write("int const %s_FONT_W = %d, %s_FONT_H = %d;\n" % (prefix, width, prefix, height))
        out.write("int const %s_CELL_W = %d, %s_CELL_H = %d, %s_COLUMNS = %d;\n" % (prefix, cell_w, prefix, cell_h, prefix, columns))
        out.write("int const %s_GLYPHS = %d;\n" % (prefix, len(CODES)))
        if len(faces) == 1:
            out.write("int const %s_PEN_X = %d, %s_BASELINE = %d, %s_CAP = %d, %s_EM = %d, %s_ASCENT = %d, %s_DESCENT = %d;\n"
                      % (prefix, pen_x, prefix, baselines[0], prefix, caps[0], prefix, size, prefix, ascents[0], prefix, descents[0]))
        else:
            out.write("int const %s_FACES = %d, %s_PEN_X = %d, %s_EM = %d;\n" % (prefix, len(faces), prefix, pen_x, prefix, size))
            out.write("// per face: the baseline in its cells, and its ascent and descent as the browser takes them, in ems\n")
            out.write("int const %s_BASELINE[%d] = { %s };\n" % (prefix, len(faces), ", ".join(str(b) for b in baselines)))
            out.write("float const %s_ASCENT[%d] = { %s };\n" % (prefix, len(faces), ", ".join("%.4ff" % a for a, _ in ems)))
            out.write("float const %s_DESCENT[%d] = { %s };\n" % (prefix, len(faces), ", ".join("%.4ff" % d for _, d in ems)))
        if len(faces) == 1:
            out.write("// each character's advance in pixels at %s_EM\n" % prefix)
        else:
            out.write("// each character's advance in thousandths of an em, face after face\n")
        out.write("int const %s_ADVANCE[%d] = {\n" % (prefix, len(advances)))
        for i in range(0, len(advances), 16):
            out.write("    " + ", ".join(str(a) for a in advances[i:i + 16]) + ",\n")
        out.write("};\n")
        if extra:
            out.write("// the Polish letters of the Esc menu (bytes 0x80..0x8F: %s), after the characters above, face after face:\n"
                      % " ".join(chr(c) for c in EXTRA))
            out.write("// Akshar SemiBold, then Akshar Regular. Their advances in pixels at %s_EM\n" % prefix)
            out.write("int const %s_EXTRA = %d, %s_EXTRA_FACES = %d;\n" % (prefix, len(EXTRA), prefix, len(extra)))
            out.write("int const %s_EXTRA_ADVANCE[%d] = {\n" % (prefix, len(extra_advances)))
            for i in range(0, len(extra_advances), 16):
                out.write("    " + ", ".join(str(a) for a in extra_advances[i:i + 16]) + ",\n")
            out.write("};\n")
    print("wrote", png, inc, "baselines", baselines, "ascents", ascents, "descents", descents, width, height)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.normpath(os.path.join(here, "..", ".."))
    parser = argparse.ArgumentParser()
    parser.add_argument("--font", required=True, help="the variable Akshar TTF")
    parser.add_argument("--ui-font", help="the variable Overpass TTF: makes the chat lines' font too")
    args = parser.parse_args()

    # SIZE 64 (the em): capitals of 46 pixels
    # with EXTRA in SemiBold and in Regular (drawn at 500, as the chat's image has Akshar Regular)
    atlas([(args.font, 600, 600)], 64, 80, 96, 25, 8,
          os.path.join(root, "textures", "hud_font.png"), os.path.join(root, "src", "tron", "gHudFont.inc"),
          "HUD", "Akshar SemiBold", extra=[(args.font, 600, 600), (args.font, 400, 500)])
    if args.ui_font:
        # the faces in gHudDraw.h's order: Overpass 400 (the chat's words), Overpass 600 (names, labels), Akshar 400
        # (the events' words). A smaller em: the chat's text is at most 25 pixels. The advances are the page's weights;
        # the letters are drawn a step heavier and their edges lifted (gamma .7), as the webview's text renderer
        # thickens small light text on a dark ground (measured against the page's overlay, the same lines side by side)
        atlas([(args.ui_font, 400, 590), (args.ui_font, 600, 760), (args.font, 400, 500)], 40, 56, 64, 36, 6,
              os.path.join(root, "textures", "hud_font_chat.png"), os.path.join(root, "src", "tron", "gHudFontChat.inc"),
              "CHAT", "Overpass Regular, Overpass SemiBold, Akshar Regular", gamma=.7)


if __name__ == "__main__":
    main()
