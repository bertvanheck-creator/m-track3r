"""Packs the manual's pictures: img/*.png -> img/webp/*.webp (0.3.255: a quarter of the size, the text stays sharp). Run by build_manual.ps1; needs Pillow.
A picture that has not changed since its .webp was made is left alone. Without Pillow the manual simply embeds the PNG files."""
import io, os, pathlib
from PIL import Image
img = pathlib.Path(__file__).resolve().parent / 'img'
out = img / 'webp'
out.mkdir(exist_ok=True)
for f in sorted(img.glob('*.png')):
    w = out / (f.stem + '.webp')
    if w.exists() and w.stat().st_mtime >= f.stat().st_mtime:
        continue
    im = Image.open(f).convert('RGB')
    lossy, exact = io.BytesIO(), io.BytesIO()
    im.save(lossy, 'WEBP', quality=75, method=6, use_sharp_yuv=True)
    im.save(exact, 'WEBP', lossless=True, quality=90, method=6)
    best = exact if exact.tell() <= lossy.tell() else lossy
    w.write_bytes(best.getvalue())
    print(f.name, f.stat().st_size, '->', best.tell(), 'lossless' if best is exact else '')
for w in out.glob('*.webp'):
    if not (img / (w.stem + '.png')).exists():
        w.unlink()
