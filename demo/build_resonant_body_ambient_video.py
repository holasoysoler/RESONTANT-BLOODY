#!/usr/bin/env python3
import os
import random
import subprocess

from PIL import Image, ImageDraw

ROOT = "/home/soler/orca/workspaces/REA/Elements/demo"
BG = os.path.join(ROOT, "resonant_body_ambient_bg.png")
STAGE = os.path.join(ROOT, "resonant_body_ambient_stage.mp4")
WAV = os.path.join(ROOT, "resonant_body_ambient.wav")
BASE = "/tmp/elements-rea/resonant_body_ambient_base.mp4"
SCAN = "/tmp/elements-rea/vhs_scanlines.png"
TRACK = "/tmp/elements-rea/vhs_tracking.png"
OUT = os.path.join(ROOT, "resonant_body_ambient_vhs.mp4")
BASE_FILTER = "/tmp/elements-rea/resonant_body_ambient_base_filter.txt"
VHS_FILTER = "/tmp/elements-rea/resonant_body_ambient_vhs_filter.txt"

MONO = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
MONOB = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"

DUR = 60.0
sections = [
    ("DRIFT I", 0.0, 15.0, "0x35C9B0",
     "bowed drone / low wind / sparse plucks"),
    ("DRIFT II", 15.0, 30.0, "0x69A9E8",
     "wind layers / string plucks / feedback rises"),
    ("DRIFT III", 30.0, 45.0, "0xFF9A3C",
     "reverb freeze / high wind / grain bursts"),
    ("DISSOLVE", 45.0, 60.0, "0xE85D8A",
     "freeze release / long tail / ring-out"),
]

x0, x1 = 36, 1244
ty, th = 668, 38


def make_vhs_overlays():
    # Scanlines: every other line slightly dark, alpha-composited over the tape image.
    img = Image.new("RGBA", (1280, 720), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    for y in range(0, 720, 2):
        d.line([(0, y), (1280, y)], fill=(0, 0, 0, 30))
    # subtle vertical banding / edge falloff
    for x in range(0, 1280, 4):
        d.line([(x, 0), (x, 720)], fill=(0, 0, 0, 6))
    img.save(SCAN)

    # Rolling tracking-noise band (fine streaks, kept subtle so the UI stays readable).
    rng = random.Random(17)
    band = Image.new("RGBA", (1280, 12), (0, 0, 0, 0))
    bd = ImageDraw.Draw(band)
    for y in range(12):
        for _ in range(24):
            x = rng.randint(0, 1279)
            w = rng.randint(2, 30)
            a = rng.randint(10, 55)
            col = 255 if rng.random() < 0.65 else 0
            bd.line([(x, y), (min(1279, x + w), y)], fill=(col, col, col, a))
    band.save(TRACK)


def build_base():
    parts = []
    parts.append("[0:v][1:v]overlay=160:82:format=auto:shortest=1[base]")
    chain = []
    for name, a, b, color, desc in sections:
        xa = x0 + (a / DUR) * (x1 - x0)
        xb = x0 + (b / DUR) * (x1 - x0)
        bx = int(round(xa)) + 1
        bw = max(8, int(round(xb)) - 2 - bx)
        enable = f"between(t,{a:.6f},{b:.6f})"
        chain += [
            f"drawbox=x={bx}:y={ty}:w={bw}:h={th}:color={color}@0.95:t=2:enable='{enable}'",
            f"drawtext=fontfile={MONOB}:text='{name}':fontsize=12:fontcolor={color}:"
            f"x={bx + 11}:y={ty + 12}:enable='{enable}'",
            f"drawtext=fontfile={MONO}:text='{desc}':fontsize=12:fontcolor=0xC8DCD2:"
            f"x=390:y=640:enable='{enable}'",
        ]
    chain += [
        f"drawtext=fontfile={MONOB}:text='AI PERFORMANCE %{{pts\\:hms}}':"
        f"fontsize=14:fontcolor=0x9FE8D8:x=690:y=30[vout]"
    ]
    parts.append("[base]" + ",".join(chain))
    with open(BASE_FILTER, "w") as f:
        f.write(";".join(parts))

    cmd = [
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-loop", "1", "-framerate", "30", "-t", f"{DUR}", "-i", BG,
        "-i", STAGE,
        "-/filter_complex", BASE_FILTER,
        "-map", "[vout]", "-t", f"{DUR}",
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "18", "-pix_fmt", "yuv420p",
        "-an", BASE,
    ]
    subprocess.run(cmd, check=True)


def build_vhs():
    # Compose VHS degradation, scanlines, tracking noise and VCR OSD.
    graph = (
        "[0:v]scale=800:450:flags=bilinear,gblur=sigma=0.28,"
        "scale=1280:720:flags=bilinear,"
        "format=yuv420p,"
        "chromashift=cbh=2:cbv=1:crh=-2:crv=-1,"
        "rgbashift=rh=-1:bh=1,"
        "eq=contrast=1.04:brightness=0.025:saturation=0.86:gamma=1.02,"
        "noise=alls=6:allf=t+u,"
        "vignette=angle=PI/5.5,"
        "gblur=sigma=0.20[vhs];"
        "[vhs][2:v]overlay=0:0:format=auto:shortest=1[sl];"
        "[sl][3:v]overlay=0:'mod(t*75,760)-16':format=auto:shortest=1[tr];"
        f"[tr]drawtext=fontfile={MONOB}:text='PLAY ▶':fontsize=14:fontcolor=0xEDEDE4:"
        "borderw=1:bordercolor=0x101010:x=8:y=2,"
        f"drawtext=fontfile={MONOB}:text='SP':fontsize=12:fontcolor=0xEDEDE4:"
        "borderw=1:bordercolor=0x101010:x=1228:y=3[vout]"
    )
    with open(VHS_FILTER, "w") as f:
        f.write(graph)

    cmd = [
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
        "-i", BASE,
        "-i", WAV,
        "-loop", "1", "-framerate", "30", "-i", SCAN,
        "-loop", "1", "-framerate", "30", "-i", TRACK,
        "-/filter_complex", VHS_FILTER,
        "-map", "[vout]", "-map", "1:a",
        "-t", f"{DUR}",
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "21", "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "192k",
        "-movflags", "+faststart", OUT,
    ]
    subprocess.run(cmd, check=True)


if __name__ == "__main__":
    make_vhs_overlays()
    build_base()
    build_vhs()
    print("wrote", OUT)
