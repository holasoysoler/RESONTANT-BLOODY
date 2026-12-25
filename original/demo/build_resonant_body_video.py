#!/usr/bin/env python3
import os
import subprocess

ROOT = "/home/soler/orca/workspaces/REA/Elements/demo"
BG = os.path.join(ROOT, "resonant_body_bg.png")
STAGE = os.path.join(ROOT, "resonant_body_stage.mp4")
WAV = os.path.join(ROOT, "resonant_body_song.wav")
OUT = os.path.join(ROOT, "resonant_body_autopilot.mp4")
FILTER = "/tmp/elements-rea/resonant_body_filter.txt"

MONO = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
MONOB = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"

BAR = 4 * 60.0 / 110.0
DUR = 56.0
sections = [
    ("INTRO", 0.0, 4 * BAR, "0xFF9A3C",
     "sparse mallet theme / pad chords / soft pulse"),
    ("VERSE", 4 * BAR, 12 * BAR, "0x35C9B0",
     "modal pluck lead / moving bass / snare enters"),
    ("CHORUS", 12 * BAR, 20 * BAR, "0x69A9E8",
     "string-model lead / arp / 5-string pad / 16th hats"),
    ("OUTRO", 20 * BAR, 24 * BAR, "0xE85D8A",
     "reprise / long final Dm / wide space"),
    ("TAIL", 24 * BAR, DUR, "0x8B9A90",
     "string and reverb ring-out"),
]

x0, x1 = 36, 1244
ty, th = 668, 38

parts = []
parts.append("[0:v][1:v]overlay=160:82:format=auto:shortest=1[base]")
chain = []

# active section outline + bright section label + now-playing description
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

with open(FILTER, "w") as f:
    f.write(";".join(parts))

cmd = [
    "ffmpeg", "-y", "-hide_banner", "-loglevel", "warning",
    "-loop", "1", "-framerate", "30", "-t", f"{DUR}", "-i", BG,
    "-i", STAGE,
    "-i", WAV,
    "-/filter_complex", FILTER,
    "-map", "[vout]", "-map", "2:a",
    "-t", f"{DUR}",
    "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-pix_fmt", "yuv420p",
    "-c:a", "aac", "-b:a", "192k",
    "-movflags", "+faststart",
    OUT,
]
subprocess.run(cmd, check=True)
print("wrote", OUT)
