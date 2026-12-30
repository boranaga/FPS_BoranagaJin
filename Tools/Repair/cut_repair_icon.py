"""Cuts color.png out along outline.png, both of make_repair_icon.py. usage: python cut_repair_icon.py <folder>"""
import os
import sys
from PIL import Image

folder = sys.argv[1]
color = Image.open(os.path.join(folder, "color.png")).convert("RGB")
color.putalpha(Image.open(os.path.join(folder, "outline.png")).convert("L").point(lambda v: min(255, v * 2)))
color = color.crop(color.getbbox())
side = int(max(color.size) * 1.06)
icon = Image.new("RGBA", (side, side))
icon.paste(color, ((side - color.width) // 2, (side - color.height) // 2))
icon.resize((256, 256), Image.LANCZOS).save(os.path.join(folder, "RepairKitImg.png"))
