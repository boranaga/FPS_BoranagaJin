# Draw the proposed chase-game changes on the top view of TestWorld_2 (proposal only).
import json, math, os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
G = json.load(open(os.path.join(HERE, "geo.json")))
img = Image.open(os.path.join(HERE, "preview", "top.png")).convert("RGB")
img = Image.eval(img, lambda v: int(v * 0.75))
d = ImageDraw.Draw(img)
font = ImageFont.truetype("C:/Windows/Fonts/malgunbd.ttf", 30)
small = ImageFont.truetype("C:/Windows/Fonts/malgunbd.ttf", 26)


def px(x, y):
    return 800 + (x / 100 - 121.5) * 17.5, 1050 - ((-y / 100) + 66) * 17.5


def tag(x, y, s, colour):
    box = d.textbbox((x, y), s, font=small, anchor="mm")
    d.rectangle((box[0] - 6, box[1] - 4, box[2] + 6, box[3] + 4), fill=(0, 0, 0))
    d.text((x, y), s, font=small, fill=colour, anchor="mm")


# new connections that turn dead ends into loops
LINKS = [("A", (10767, 3150), (10767, 2350)), ("D", (12756, 9380), (12756, 11120)),
         ("E", (9480, 6029), (9150, 6029)), ("F", (12050, 9143), (12420, 9143))]
for name, a, b in LINKS:
    p, q = px(*a), px(*b)
    d.line([p, q], fill=(40, 255, 90), width=34)
    tag((p[0] + q[0]) / 2 + 38, (p[1] + q[1]) / 2 - 26, name, (40, 255, 90))

# things that cut long straight views
BREAKERS = [(10800, 4500), (10800, 7700), (8800, 7500), (8800, 10400), (13300, 4700), (14800, 8500)]
for i, (x, y) in enumerate(BREAKERS):
    p = px(x + (110 if i % 2 else -110), y)
    d.rectangle((p[0] - 38, p[1] - 13, p[0] + 38, p[1] + 13), fill=(255, 70, 60))

# hiding nooks behind crate stacks, spread over the rooms
rooms = [(x, y) for _, x, y in G["rooms"] if y > 2600]
picked = [max(rooms, key=lambda r: r[0] + r[1])]
while len(picked) < 10:
    picked.append(max(rooms, key=lambda r: min(math.dist(r, s) for s in picked)))
for x, y in picked:
    p = px(x + 230, y + 120)
    d.ellipse((p[0] - 17, p[1] - 17, p[0] + 17, p[1] + 17), fill=(60, 170, 255))

# doors the player can slam behind them
for x, y in [(10767, 3050), (12756, 9550), (9380, 6029), (12230, 9143)]:
    p = px(x, y)
    d.rectangle((p[0] - 9, p[1] - 34, p[0] + 9, p[1] + 34) if x in (9380, 12230)
                else (p[0] - 34, p[1] - 9, p[0] + 34, p[1] + 9), fill=(255, 210, 40))

panel = Image.new("RGB", (img.width, 170), (12, 12, 14))
e = ImageDraw.Draw(panel)
for i, (colour, text) in enumerate([((40, 255, 90), "새 연결 통로 4곳 (막다른 길 → 순환로)"),
                                    ((255, 70, 60), "장애물 6곳 (긴 직선 시야 차단)"),
                                    ((60, 170, 255), "몸을 숨기는 가림막 10곳"),
                                    ((255, 210, 40), "닫고 도망칠 수 있는 문 4개")]):
    x, y = 60 + (i % 2) * 780, 30 + (i // 2) * 65
    e.rectangle((x, y, x + 40, y + 32), fill=colour)
    e.text((x + 56, y - 6), text, font=font, fill=(240, 240, 240))
out = Image.new("RGB", (img.width, img.height + panel.height))
out.paste(img, (0, 0))
out.paste(panel, (0, img.height))
out.save(os.path.join(HERE, "preview", "chase_proposal.png"))
print("ok")
