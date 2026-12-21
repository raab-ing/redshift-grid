from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT_PATH = ROOT / "resources" / "GeistMono-Regular.ttf"
OUT_PATH = ROOT / "resources" / "glyphatlas.png"
GLYPHS = [",", ".", "~", ";", "r", "!", "*", "$", "/", "0", "&", "x", "<", ">", ")", "e"]
CELL = 22  # 2x representation of the source page's 11px grid cell

font = ImageFont.truetype(str(FONT_PATH), 18)
atlas = Image.new("RGBA", (CELL * len(GLYPHS), CELL), (0, 0, 0, 0))
draw = ImageDraw.Draw(atlas)
for index, glyph in enumerate(GLYPHS):
    cx = index * CELL + CELL / 2
    cy = CELL / 2 + 0.5
    draw.text((cx, cy), glyph, font=font, fill=(255, 255, 255, 255), anchor="mm")
atlas.save(OUT_PATH)
print(OUT_PATH, atlas.size, OUT_PATH.stat().st_size)
