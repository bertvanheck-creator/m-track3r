# Paints Blender frames over with ComfyUI (Z-Image Turbo img2img, local server http://127.0.0.1:8188): the render gives the pose, the framing and the
# six fingers, the model the look.
#   python comfy_paint.py <frames_dir> <prefix> <out_dir> <frames e.g. 1-120 or 1,2,30> <style> <denoise> [seed] [single]
# Writes <out_dir>/<prefix>_<NNNN>.png (1280 x 720).
import json, os, shutil, sys, time, urllib.request

URL = "http://127.0.0.1:8188"
COMFY = r"C:\Users\bertv\AppData\Local\Comfy-Desktop\ComfyUI-Shared"
STYLES = {
    "glass": "a surreal ethereal hand with six fingers, made of translucent glowing glass and liquid light, glowing cyan and magenta veins of light inside "
             "the fingers and the palm, iridescent opal surface, bright bioluminescent fingertips, floating in pure black darkness, cinematic rim light, "
             "photorealistic 3d render, ultra detailed, sharp focus, black background",
    "runes": "an ancient mystical hand with six fingers, pale porcelain skin covered in fine glowing golden runes and ornate tattoos, gold leaf fingertips, "
             "thin wisps of glowing smoke around it, deep black background with a few faint stars, cinematic dramatic lighting, fantasy concept art, "
             "ultra detailed, sharp focus",
    "cosmic": "a giant cosmic hand with six fingers made of swirling nebula and stars, the skin is translucent deep space with galaxies inside, glowing "
              "violet and teal starlight along the edges of the fingers, sparkling stardust, pure black background, cinematic, ultra detailed, sharp focus",
}

def frames_of(spec):
    out = []
    for part in spec.split(","):
        if "-" in part: a, b = part.split("-"); out += list(range(int(a), int(b) + 1))
        else: out.append(int(part))
    return out

def graph(img, prompt, denoise, seed, prefix):
    return {
        "30": {"class_type": "CLIPLoader", "inputs": {"clip_name": "qwen_3_4b.safetensors", "type": "lumina2", "device": "default"}},
        "29": {"class_type": "VAELoader", "inputs": {"vae_name": "ae.safetensors"}},
        "28": {"class_type": "UNETLoader", "inputs": {"unet_name": "z_image_turbo_bf16.safetensors", "weight_dtype": "default"}},
        "11": {"class_type": "ModelSamplingAuraFlow", "inputs": {"model": ["28", 0], "shift": 3}},
        "27": {"class_type": "CLIPTextEncode", "inputs": {"clip": ["30", 0], "text": prompt}},
        "33": {"class_type": "ConditioningZeroOut", "inputs": {"conditioning": ["27", 0]}},
        "40": {"class_type": "LoadImage", "inputs": {"image": img}},
        "42": {"class_type": "ImageScale", "inputs": {"image": ["40", 0], "upscale_method": "lanczos", "width": 1280, "height": 720, "crop": "disabled"}},
        "41": {"class_type": "VAEEncode", "inputs": {"pixels": ["42", 0], "vae": ["29", 0]}},
        "3": {"class_type": "KSampler", "inputs": {"model": ["11", 0], "positive": ["27", 0], "negative": ["33", 0], "latent_image": ["41", 0],
                                                    "seed": seed, "steps": 10, "cfg": 1, "sampler_name": "res_multistep", "scheduler": "simple", "denoise": denoise}},
        "8": {"class_type": "VAEDecode", "inputs": {"samples": ["3", 0], "vae": ["29", 0]}},
        "9": {"class_type": "SaveImage", "inputs": {"images": ["8", 0], "filename_prefix": prefix}},
    }

def post(path, body):
    req = urllib.request.Request(URL + path, data=json.dumps(body).encode(), headers={"Content-Type": "application/json"})
    return json.loads(urllib.request.urlopen(req, timeout=60).read())

def get(path):
    return json.loads(urllib.request.urlopen(URL + path, timeout=60).read())

def main():
    src, prefix, out, spec, style, denoise = sys.argv[1:7]
    seed = int(sys.argv[7]) if len(sys.argv) > 7 else 777
    denoise = float(denoise)
    os.makedirs(out, exist_ok=True)
    prompt = STYLES.get(style, style)
    if len(sys.argv) > 8 and sys.argv[8] == "single":   # (frames where curled fingers near the wrist were read as a second hand)
        prompt = "one single hand only, " + prompt + ", exactly one hand in the picture, no second hand, no extra fingers below the palm"
    for n in frames_of(spec):
        name = "%s_%04d.png" % (prefix, n)
        dst = os.path.join(out, name)
        if os.path.exists(dst): continue
        tag = "mtvis_%s_%s" % (prefix, n)
        shutil.copy(os.path.join(src, name), os.path.join(COMFY, "input", tag + ".png"))
        pid = post("/prompt", {"prompt": graph(tag + ".png", prompt, denoise, seed, "mtvis/" + tag)})["prompt_id"]
        t0 = time.time()
        while True:
            h = get("/history/" + pid)
            if pid in h and h[pid].get("outputs"):
                imgs = h[pid]["outputs"]["9"]["images"]
                f = imgs[0]
                shutil.copy(os.path.join(COMFY, "output", f["subfolder"], f["filename"]), dst)
                break
            if pid in h and h[pid].get("status", {}).get("status_str") == "error":
                raise SystemExit("ComfyUI error on frame %d: %s" % (n, json.dumps(h[pid]["status"])[:600]))
            if time.time() - t0 > 300: raise SystemExit("timeout on frame %d" % n)
            time.sleep(0.4)
        print("frame", n, "%.1f s" % (time.time() - t0), flush=True)

main()
