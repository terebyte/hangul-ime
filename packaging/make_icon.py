#!/usr/bin/python3
"""Draw the icons on the device (needs fonts-noto-cjk): icon_100.png for the
launcher, ../icon.png (256) for the store listing."""
import os
from PIL import Image, ImageDraw, ImageFont

FONT = '/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc'
here = os.path.dirname(os.path.abspath(__file__))
for name, size in (('icon_100.png', 100), ('../icon.png', 256)):
    img = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((0, 0, size - 1, size - 1), radius=size // 5, fill='#1d4ed8')
    font = ImageFont.truetype(FONT, int(size * 0.62), index=1)
    box = d.textbbox((0, 0), '한', font=font)
    x = (size - (box[2] - box[0])) / 2 - box[0]
    y = (size - (box[3] - box[1])) / 2 - box[1]
    d.text((x, y), '한', font=font, fill='#ffffff')
    img.save(os.path.join(here, name))
