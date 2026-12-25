from PIL import Image, ImageDraw, ImageFont

W, H = 1280, 720
BG_TOP = (12, 16, 15)
BG_BOTTOM = (7, 10, 9)
INK = (237, 233, 223)
MUTED = (139, 154, 144)
AMBER = (255, 154, 60)
TEAL = (53, 201, 176)
SKY = (105, 169, 232)
PINK = (232, 93, 138)
GOLD = (255, 210, 122)

mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
monob = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"
sansb = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

f_title = ImageFont.truetype(sansb, 34)
f_sub = ImageFont.truetype(mono, 12)
f_badge = ImageFont.truetype(monob, 13)
f_now = ImageFont.truetype(monob, 13)
f_small = ImageFont.truetype(mono, 11)
f_sec = ImageFont.truetype(monob, 12)

DURATION = 60.0
sections = [
    ("DRIFT I", 0.0, 15.0, TEAL),
    ("DRIFT II", 15.0, 30.0, SKY),
    ("DRIFT III", 30.0, 45.0, AMBER),
    ("DISSOLVE", 45.0, 60.0, PINK),
]

img = Image.new("RGB", (W, H), BG_TOP)
d = ImageDraw.Draw(img)
for y in range(H):
    t = y / (H - 1)
    r = int(BG_TOP[0] + (BG_BOTTOM[0] - BG_TOP[0]) * t)
    g = int(BG_TOP[1] + (BG_BOTTOM[1] - BG_TOP[1]) * t)
    b = int(BG_TOP[2] + (BG_BOTTOM[2] - BG_TOP[2]) * t)
    d.line([(0, y), (W, y)], fill=(r, g, b))
for y in range(0, H, 3):
    d.line([(0, y), (W, y)], fill=(max(0, BG_TOP[0] - 2), max(0, BG_TOP[1] - 2), max(0, BG_TOP[2] - 2)))

# header
d.text((36, 18), "RESONANT BODY", font=f_title, fill=INK)
d.text((38, 58), "GENERATIVE AMBIENT  ·  REAL RESONANT BODY FIRMWARE STAGE  ·  SEED 20261224",
       font=f_sub, fill=(125, 165, 150))
d.rounded_rectangle([1022, 18, 1244, 62], radius=12, fill=(18, 38, 32), outline=TEAL, width=2)
d.text((1052, 31), "AI IN CONTROL", font=f_badge, fill=(135, 255, 205))

# stage frame
sx, sy, sw, sh = 160, 82, 960, 540
d.rounded_rectangle([sx - 3, sy - 3, sx + sw + 3, sy + sh + 3], radius=14, fill=(8, 12, 11),
                    outline=(38, 66, 56), width=2)

# footer labels
d.text((36, 640), "RESONANT BODY // AMBIENT FEEDBACK", font=f_now, fill=GOLD)
d.text((1244, 640), "60 S · FREE TIME · GENERATIVE · SEED 20261224", font=f_small, fill=MUTED, anchor="ra")

# timeline
x0, x1 = 36, 1244
ty, th = 668, 38
for name, a, b, col in sections:
    xa = x0 + (a / DURATION) * (x1 - x0)
    xb = x0 + (b / DURATION) * (x1 - x0)
    d.rounded_rectangle([xa + 1, ty, xb - 2, ty + th], radius=8, fill=(10, 15, 13),
                        outline=(48, 68, 59), width=2)
    d.text((xa + 12, ty + 12), name, font=f_sec, fill=(135, 155, 145))

# tick marks every 5 s
for sec in range(0, 61, 5):
    x = x0 + (min(sec, 60) / DURATION) * (x1 - x0)
    d.line([(x, ty + th + 2), (x, ty + th + 7)], fill=(42, 62, 53), width=1)

img.save("/home/soler/orca/workspaces/REA/Elements/demo/resonant_body_ambient_bg.png")
print("saved")
