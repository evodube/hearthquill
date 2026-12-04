"""The hide the cover is cut from, as the preview's drawHide() paints it but without the chalk line: the run's Leather
(the vanilla leather01 texture tiled, multiplied warm brown) inside the hide's outline, the rest transparent. The plugin
draws the chalk line, the cuts and the paste over it live. Written raw (u32 width, u32 height, RGBA rows) to
data/SKSE/Plugins/Hearthquill/Bind/hide.raw."""
import math, os, struct
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
HW, HD = 66, 48
W, H = HW * 10, HD * 10
leather = Image.open(os.path.join(HERE, '..', 'preview', 'assets', 'leather01.png')).convert('RGBA')
img = Image.new('RGBA', (W, H), (0x5e, 0x3d, 0x26, 255))
# leather01 is a whole skin with its own outline: laid twice, the second offset, so the hide has no bare patches
for ox, oy in ((-leather.width // 2, -leather.height // 3), (0, 0)):
    for y in range(oy, H, leather.height):
        for x in range(ox, W, leather.width):
            img.alpha_composite(leather, (max(x, 0), max(y, 0)), (max(-x, 0), max(-y, 0)))
r, g, b, _ = img.split()
mul = lambda ch, k: ch.point(lambda v: v * k // 255)
img = Image.merge('RGB', (mul(r, 0x9a), mul(g, 0x6a), mul(b, 0x44)))
path = []
for k in range(36):
    a = k / 36 * math.pi * 2
    rr = 1 + .06 * math.sin(a * 5 + 1) + .04 * math.sin(a * 9)
    path.append((HW * 5 + math.cos(a) * HW * 4.85 * rr * (1 if abs(math.cos(a)) > .7 else .97), HD * 5 + math.sin(a) * HD * 4.9 * rr))
mask = Image.new('L', (W, H), 0)
ImageDraw.Draw(mask).polygon(path, fill=255)
img.putalpha(mask)
out = os.path.join(HERE, '..', 'data', 'SKSE', 'Plugins', 'Hearthquill', 'Bind', 'hide.raw')
with open(out, 'wb') as f:
    f.write(struct.pack('<II', W, H)); f.write(img.tobytes())
img.save('/tmp/hide_base.png')
print(out, os.path.getsize(out))
