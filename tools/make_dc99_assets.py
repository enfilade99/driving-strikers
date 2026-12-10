#!/usr/bin/env python3
"""Generate DC99's own replacement files for things the retail disc lacks.
Output goes to disc/assets/dc99/ (added to the CDI by ds_cdi_patch.py).
Needs Pillow:  pip install pillow
"""
import math, os, random, struct, wave
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(__file__), '..', 'disc', 'assets', 'dc99')
os.makedirs(OUT, exist_ok=True)
S = 64

def chevron(right=True):
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    pts = [(20, 10), (46, 32), (20, 54)] if right else [(44, 10), (18, 32), (44, 54)]
    d.line(pts, fill=(0, 0, 0, 160), width=14, joint='curve')
    d.line(pts, fill=(255, 255, 255, 255), width=9, joint='curve')
    return im

def cpu_icon():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle((2, 14, 61, 49), radius=8, fill=(0, 0, 0, 170), outline=(255, 255, 255, 255), width=3)
    try:
        f = ImageFont.truetype('DejaVuSans-Bold.ttf', 20)
    except OSError:
        f = ImageFont.load_default()
    d.text((32, 32), 'CPU', font=f, fill=(255, 255, 255, 255), anchor='mm')
    return im

chevron(True).save(os.path.join(OUT, 'chevron_right.png'))
chevron(False).save(os.path.join(OUT, 'chevron_left.png'))
cpu_icon().save(os.path.join(OUT, 'cpu.png'))

# boost.wav: short filtered-noise whoosh, 22050 Hz mono 16-bit
rate, n = 22050, int(22050 * 0.45)
random.seed(99); lp = 0.0; frames = bytearray()
for i in range(n):
    t = i / n
    env = math.sin(math.pi * min(1.0, t * 1.6)) ** 2 * (1 - t) ** 0.5
    a = 0.08 + 0.5 * t                       # filter opens up: rising whoosh
    lp += a * (random.uniform(-1, 1) - lp)
    frames += struct.pack('<h', int(max(-1, min(1, lp * env * 2.2)) * 20000))
with wave.open(os.path.join(OUT, 'boost.wav'), 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(bytes(frames))

for f in sorted(os.listdir(OUT)):
    print(f, os.path.getsize(os.path.join(OUT, f)))
