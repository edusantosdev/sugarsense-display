"""Build and run the pixel clock's pure code on a computer.

    python3 tools/pixel_test.py                  the logic tests
    python3 tools/pixel_test.py --render FILE    plus every face on one sheet (needs Pillow)

The rules both boards share (zones, the 15 minutes, the change) are tested by
tools/host_test.py; this is the 32 x 8 half: the faces, the light, the Wi-Fi
setup packets.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, ".."))
SRC = os.path.join(ROOT, "test", "pixel_main.cpp")
SHARED = os.path.join(ROOT, "firmware", "SugarSenseShared", "src")
# The inks as a screen shows them (the clock's own LED values: px_ui.h).
INKS = [None, (0x65, 0xB7, 0x41), (0xFD, 0x8D, 0x38), (0xFF, 0x50, 0x50), (235, 238, 242), (150, 158, 170),
        (120, 128, 140), (0x34, 0xC0, 0x6E)]
CELL, GAP, PAD, COLS = 15, 3, 20, 3


def sheet(text, out):
    from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
    lines = text.split("\n")
    faces = [(lines[i], lines[i + 1:i + 9]) for i in range(0, len(lines) - 8, 9)]
    font = ImageFont.truetype(os.path.join(ROOT, "assets", "fonts", "inter_medium.ttf"), 18)
    w, h = 32 * CELL + 2 * PAD, 8 * CELL + 2 * PAD
    rows = (len(faces) + COLS - 1) // COLS
    page = Image.new("RGB", (COLS * (w + 24) + 24, rows * (h + 48) + 24), (24, 27, 32))
    for i, (name, face) in enumerate(faces):
        body = Image.new("RGB", (w, h), (24, 27, 32))
        d = ImageDraw.Draw(body)
        d.rounded_rectangle((0, 0, w - 1, h - 1), 16, fill=(4, 5, 6), outline=(90, 94, 100), width=3)
        light = Image.new("RGB", (w, h))
        ld = ImageDraw.Draw(light)
        for y, row in enumerate(face):
            for x, ink in enumerate(row):
                x0, y0 = PAD + x * CELL, PAD + y * CELL
                box = (x0, y0, x0 + CELL - GAP - 1, y0 + CELL - GAP - 1)
                d.rounded_rectangle(box, 3, fill=(14, 15, 17))
                if ink != "0":
                    ld.rounded_rectangle(box, 3, fill=INKS[int(ink)])
        glow = light.filter(ImageFilter.GaussianBlur(8)).point(lambda v: int(v * 0.5))
        x, y = 24 + (i % COLS) * (w + 24), 24 + (i // COLS) * (h + 48)
        page.paste(ImageChops.lighter(ImageChops.add(body, glow), light), (x, y))
        ImageDraw.Draw(page).text((x + 4, y + h + 6), name, font=font, fill=(170, 176, 186))
    page.save(out)
    print("rendered", len(faces), "faces to", out)


def main():
    with tempfile.TemporaryDirectory() as work:
        exe = os.path.join(work, "pixel")
        subprocess.run(["c++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Wno-unused-function", "-I", SHARED,
                        "-o", exe, SRC], check=True)
        failed = subprocess.run([exe, "logic"]).returncode
        if "--render" in sys.argv:
            text = subprocess.run([exe, "render"], check=True, capture_output=True, text=True).stdout
            sheet(text, sys.argv[sys.argv.index("--render") + 1])
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
