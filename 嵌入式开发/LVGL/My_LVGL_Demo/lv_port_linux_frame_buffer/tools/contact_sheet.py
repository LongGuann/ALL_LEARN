#!/usr/bin/env python3
"""Arrange actual LVGL screenshots into one review image."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
files = sorted(p for p in (ROOT / "previews").glob("*.png") if p.name[:2].isdigit())
canvas = Image.new("RGB", (1560, ((len(files)+2)//3)*360+10), "#e7e8e0")
font = ImageFont.truetype("/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", 18, index=2)
for i, path in enumerate(files):
    x, y = 12 + (i % 3) * 520, 10 + (i // 3) * 360
    ImageDraw.Draw(canvas).text((x + 5, y + 3), path.stem, font=font, fill="#252c27")
    thumbnail = Image.open(path).convert("RGB").resize((512, 300), Image.Resampling.LANCZOS)
    canvas.paste(thumbnail, (x, y + 36))
canvas.save(ROOT / "previews/墨序_页面总览.png")
