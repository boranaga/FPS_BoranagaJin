"""Cuts the pictures of make_melee_icons.py out along their outlines. usage: python cut_melee_icons.py <folder>"""
import os
import sys
from PIL import Image

for name in ("Crowbar", "PipeWrench"):
    color = Image.open(os.path.join(sys.argv[1], name + ".png")).convert("RGB")
    color.putalpha(Image.open(os.path.join(sys.argv[1], name + "_outline.png")).convert("L").point(lambda v: 0 if v < 24 else min(255, v * 2)))
    color = color.crop(color.getchannel("A").getbbox())
    side = int(max(color.size) * 1.06)
    icon = Image.new("RGBA", (side, side))
    icon.paste(color, ((side - color.width) // 2, (side - color.height) // 2))
    icon.resize((256, 256), Image.LANCZOS).save(os.path.join(sys.argv[1], name + "Img.png"))
