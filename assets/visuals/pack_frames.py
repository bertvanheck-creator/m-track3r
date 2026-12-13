# Blender 3.3 script: packs rendered frames into JPEG sheets for the Visual synth.
#   blender -b -P pack_frames.py -- <frames_dir> <prefix> <count> <out_dir> <name>
# Frame n (0-based) goes to sheet n // 66, at column (n % 66) % 6 and row (n % 66) // 6, counted from the top left. Sheets are 6 frames wide;
# the first holds 66 frames (3840 x 3960), the second the rest. Written as <out_dir>/<name>_a.jpg and <name>_b.jpg.
import bpy, sys, os, numpy as np

a = sys.argv[sys.argv.index("--") + 1:]
src, prefix, count, out, name = a[0], a[1], int(a[2]), a[3], a[4]
FW, FH, COLS, PER = 640, 360, 6, 66
QUALITY = int(a[5]) if len(a) > 5 else 80
os.makedirs(out, exist_ok=True)
sheets = [list(range(0, min(PER, count))), list(range(PER, count))]
for si, frames in enumerate(sheets):
    if not frames: continue
    rows = (len(frames) + COLS - 1) // COLS
    W, H = COLS * FW, rows * FH
    top = np.zeros((H, W, 4), dtype=np.float32); top[..., 3] = 1.0
    for k, n in enumerate(frames):
        img = bpy.data.images.load(os.path.join(src, "%s_%04d.png" % (prefix, n + 1)))
        iw, ih = img.size
        px = np.empty(iw * ih * 4, dtype=np.float32); img.pixels.foreach_get(px)
        tile = px.reshape(ih, iw, 4)[::-1]                      # (Blender keeps the bottom row first)
        if (iw, ih) != (FW, FH):                                 # a bigger frame (the ComfyUI paintings are 1280 x 720): averaged down
            fx, fy = iw // FW, ih // FH
            tile = tile[:FH * fy, :FW * fx].reshape(FH, fy, FW, fx, 4).mean(axis=(1, 3))
        r, c = k // COLS, k % COLS
        top[r * FH:(r + 1) * FH, c * FW:(c + 1) * FW] = tile
        bpy.data.images.remove(img)
    sheet = bpy.data.images.new("%s_%d" % (name, si), W, H, alpha=False)
    sheet.pixels.foreach_set(top[::-1].ravel())
    sc = bpy.context.scene                                    # (saved like a render: the JPEG quality can be set; the Standard view keeps the colours)
    sc.view_settings.view_transform = 'Standard'; sc.view_settings.look = 'None'
    sc.view_settings.exposure = 0.0; sc.view_settings.gamma = 1.0
    sc.render.image_settings.file_format = 'JPEG'; sc.render.image_settings.color_mode = 'RGB'; sc.render.image_settings.quality = QUALITY
    sheet.save_render(os.path.join(out, "%s_%s.jpg" % (name, "ab"[si])), scene=sc)
    print("sheet", si, W, H, len(frames))
