# Blender 3.3 script (run: blender -b -P make_hand.py -- <out_dir> [frames]): builds the six-fingered hand of the Visual synth, animates a
# seamless 120-frame loop (24 fps) and renders it with Eevee into <out_dir>/hand_0001.png ... ; saves six_finger_hand.blend next to this script.
# The hand: a wide palm, a thumb with three bones and five fingers with three joints each. Every bone is its own capsule that turns about its base.
import bpy, bmesh, math, os, sys
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = argv[0] if argv else os.path.join(os.path.dirname(bpy.data.filepath or __file__), "frames_hand")
ONLY = [int(x) for x in argv[1].split(",")] if len(argv) > 1 and argv[1] else None   # frames to render (none: all)
HERE = os.path.dirname(os.path.abspath(__file__))
N = 120

# ---------------------------------------------------------------- a clean scene
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.frame_start, scene.frame_end = 1, N
scene.render.fps = 24

def smooth(t):
    t = max(0.0, min(1.0, t)); return t * t * (3 - 2 * t)

def capsule(name, length, r0, r1, seg=24, rings=8):
    """A capsule along +Z from 0 to length (radius r0 at the base, r1 at the tip), its origin at the base: it turns about its joint."""
    bm = bmesh.new()
    verts = []
    prof = []   # (z, r) from the bottom pole to the top pole
    for i in range(rings + 1):          # lower half sphere
        a = -math.pi / 2 + (math.pi / 2) * i / rings
        prof.append((r0 * math.sin(a), r0 * math.cos(a)))
    for i in range(1, 6):               # the shaft
        t = i / 6.0
        prof.append((length * t, r0 + (r1 - r0) * t))
    for i in range(rings + 1):          # upper half sphere
        a = (math.pi / 2) * i / rings
        prof.append((length + r1 * math.sin(a), r1 * math.cos(a)))
    rows = []
    for (z, r) in prof:
        row = []
        for j in range(seg):
            b = 2 * math.pi * j / seg
            row.append(bm.verts.new((r * math.cos(b), r * math.sin(b), z)))
        rows.append(row)
    for k in range(len(rows) - 1):
        for j in range(seg):
            a, b = rows[k][j], rows[k][(j + 1) % seg]
            c, d = rows[k + 1][(j + 1) % seg], rows[k + 1][j]
            bm.faces.new((a, b, c, d))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = True
    ob = bpy.data.objects.new(name, me)
    scene.collection.objects.link(ob)
    m = ob.modifiers.new("smooth", 'SUBSURF'); m.levels = 1; m.render_levels = 2
    return ob

# ---------------------------------------------------------------- materials
def skin_material():
    m = bpy.data.materials.new("Porcelain skin"); m.use_nodes = True
    nt = m.node_tree; n = nt.nodes; l = nt.links
    for x in list(n): n.remove(x)
    out = n.new("ShaderNodeOutputMaterial")
    bsdf = n.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.26, 0.26, 0.32, 1)
    bsdf.inputs["Subsurface"].default_value = 0.12
    bsdf.inputs["Subsurface Color"].default_value = (0.95, 0.55, 0.6, 1)
    bsdf.inputs["Roughness"].default_value = 0.24
    bsdf.inputs["Specular"].default_value = 0.6
    bsdf.inputs["Clearcoat"].default_value = 0.35
    # fine skin texture
    tex = n.new("ShaderNodeTexNoise"); tex.inputs["Scale"].default_value = 55.0; tex.inputs["Detail"].default_value = 6.0
    bump = n.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = 0.12; bump.inputs["Distance"].default_value = 0.02
    l.new(tex.outputs["Fac"], bump.inputs["Height"]); l.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    # an iridescent rim: the facing angle picks a colour from a thin-film-like ramp, and glows
    lw = n.new("ShaderNodeLayerWeight"); lw.inputs["Blend"].default_value = 0.35
    ramp = n.new("ShaderNodeValToRGB")
    cr = ramp.color_ramp
    cr.elements[0].position = 0.0; cr.elements[0].color = (0.0, 0.9, 1.0, 1)
    cr.elements[1].position = 1.0; cr.elements[1].color = (1.0, 0.1, 0.8, 1)
    e = cr.elements.new(0.5); e.color = (0.4, 0.2, 1.0, 1)
    l.new(lw.outputs["Facing"], ramp.inputs["Fac"])
    emis = n.new("ShaderNodeEmission")
    l.new(ramp.outputs["Color"], emis.inputs["Color"])
    pw = n.new("ShaderNodeMath"); pw.operation = 'POWER'; pw.inputs[1].default_value = 3.0
    l.new(lw.outputs["Fresnel"], pw.inputs[0])
    mul = n.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = 9.0
    l.new(pw.outputs[0], mul.inputs[0]); l.new(mul.outputs[0], emis.inputs["Strength"])
    add = n.new("ShaderNodeAddShader")
    l.new(bsdf.outputs[0], add.inputs[0]); l.new(emis.outputs[0], add.inputs[1])
    l.new(add.outputs[0], out.inputs[0])
    return m

def nail_material():
    m = bpy.data.materials.new("Nail"); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.9, 0.75, 0.8, 1); b.inputs["Roughness"].default_value = 0.12; b.inputs["Clearcoat"].default_value = 1.0
    return m

SKIN, NAIL = skin_material(), nail_material()

# ---------------------------------------------------------------- the hand
root = bpy.data.objects.new("Hand", None); scene.collection.objects.link(root)

def setmat(ob, mat): ob.data.materials.append(mat)

bpy.ops.mesh.primitive_cube_add(size=1)
palm = bpy.context.active_object; palm.name = "Palm"
palm.scale = (2.1, 0.5, 1.95)
palm.location = (0.0, 0.0, -0.05)
bv = palm.modifiers.new("round", 'BEVEL'); bv.width = 0.36; bv.segments = 6; bv.limit_method = 'NONE'
ss = palm.modifiers.new("smooth", 'SUBSURF'); ss.levels = 2; ss.render_levels = 3
tp = palm.modifiers.new("taper", 'SIMPLE_DEFORM'); tp.deform_method = 'TAPER'; tp.deform_axis = 'Z'; tp.factor = 0.32   # wider at the knuckles than at the wrist
bpy.ops.object.shade_smooth()
palm.parent = root; setmat(palm, SKIN)

wrist = capsule("Wrist", 3.4, 0.5, 0.62)
wrist.rotation_euler = (math.pi, 0, 0); wrist.location = (0, 0, -0.45); wrist.scale = (1.0, 0.42, 1.0); wrist.parent = root; setmat(wrist, SKIN)   # (its round end stays inside the palm)
for nm, loc, sc in (("Thumb pad", (0.5, -0.02, -0.5), (0.46, 0.2, 0.55)), ("Heel pad", (-0.52, -0.01, -0.6), (0.4, 0.18, 0.42))):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=1, segments=32, ring_count=16)
    pad = bpy.context.active_object; pad.name = nm; pad.location = loc; pad.scale = sc
    bpy.ops.object.shade_smooth(); pad.parent = root; setmat(pad, SKIN)

FING = []   # each: list of bone objects from the base
xs = [-0.82, -0.41, 0.0, 0.41, 0.82]
lens = [1.12, 1.34, 1.5, 1.42, 1.3]
for k in range(5):
    L = lens[k]
    parts = [0.46 * L, 0.30 * L, 0.24 * L]
    r = 0.2 - 0.012 * abs(k - 2)
    radii = [(r, r * 0.93), (r * 0.93, r * 0.86), (r * 0.86, r * 0.8)]
    parent = palm
    base = None
    bones = []
    for j in range(3):
        b = capsule(f"Finger{k + 1}_{j + 1}", parts[j], radii[j][0], radii[j][1])
        setmat(b, SKIN)
        if j == 0:
            b.parent = root
            b.location = (xs[k], 0.0, 0.88 - 0.05 * abs(k - 2) ** 1.5)
        else:
            b.parent = bones[-1]
            b.location = (0, 0, parts[j - 1])
        bones.append(b)
    # a nail on the back of the last bone
    tip = bones[2]
    bpy.ops.mesh.primitive_uv_sphere_add(radius=1, segments=24, ring_count=12)
    nl = bpy.context.active_object; nl.name = f"Nail{k + 1}"
    nl.scale = (radii[2][1] * 0.75, radii[2][1] * 0.32, parts[2] * 0.42)
    nl.parent = tip; nl.location = (0, radii[2][1] * 0.78, parts[2] * 0.62)
    bpy.ops.object.shade_smooth(); setmat(nl, NAIL)
    FING.append(bones)

# the thumb: from the lower side of the palm (a right hand, palm to the camera: the thumb is on the right)
TH = []
tparts = [0.62, 0.46, 0.38]
tr = [(0.24, 0.21), (0.21, 0.19), (0.19, 0.17)]
for j in range(3):
    b = capsule(f"Thumb_{j + 1}", tparts[j], tr[j][0], tr[j][1]); setmat(b, SKIN)
    if j == 0: b.parent = root; b.location = (0.95, -0.05, -0.62)
    else: b.parent = TH[-1]; b.location = (0, 0, tparts[j - 1])
    TH.append(b)
bpy.ops.mesh.primitive_uv_sphere_add(radius=1, segments=24, ring_count=12)
tn = bpy.context.active_object; tn.name = "ThumbNail"; tn.scale = (0.14, 0.06, 0.17)
tn.parent = TH[2]; tn.location = (0, 0.15, 0.24); bpy.ops.object.shade_smooth(); setmat(tn, NAIL)

# ---------------------------------------------------------------- camera, lights, world
cam_data = bpy.data.cameras.new("Camera"); cam_data.lens = 35
cam = bpy.data.objects.new("Camera", cam_data); scene.collection.objects.link(cam); scene.camera = cam
target = bpy.data.objects.new("Look", None); scene.collection.objects.link(target); target.location = (0, 0, 0.85)
tc = cam.constraints.new('TRACK_TO'); tc.target = target; tc.track_axis = 'TRACK_NEGATIVE_Z'; tc.up_axis = 'UP_Y'

def light(name, kind, loc, energy, color, size=1.0):
    d = bpy.data.lights.new(name, kind); d.energy = energy; d.color = color
    if kind == 'AREA': d.size = size
    o = bpy.data.objects.new(name, d); scene.collection.objects.link(o); o.location = loc
    c = o.constraints.new('TRACK_TO'); c.target = target; c.track_axis = 'TRACK_NEGATIVE_Z'; c.up_axis = 'UP_Y'
    return o
light("Key", 'AREA', (-3.5, -5.0, 4.5), 260, (1.0, 0.94, 0.88), 2.5)
light("Rim cyan", 'AREA', (-4.5, 4.0, 2.5), 900, (0.2, 0.85, 1.0), 1.5)
light("Rim magenta", 'AREA', (4.5, 3.5, 1.5), 900, (1.0, 0.2, 0.8), 1.5)
light("Fill", 'AREA', (3.0, -4.0, -1.5), 50, (0.5, 0.55, 1.0), 4.0)

world = bpy.data.worlds.new("World"); scene.world = world; world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.0, 0.0, 0.0, 1)

r = scene.render
r.engine = 'BLENDER_EEVEE'
r.resolution_x, r.resolution_y, r.resolution_percentage = 640, 360, 100
r.image_settings.file_format = 'PNG'; r.image_settings.color_mode = 'RGB'
e = scene.eevee
e.taa_render_samples = 48
e.use_bloom = True; e.bloom_threshold = 0.9; e.bloom_intensity = 0.06; e.bloom_radius = 5.0
e.use_gtao = True; e.use_ssr = True; e.use_soft_shadows = True
scene.view_settings.view_transform = 'Standard'; scene.view_settings.look = 'None'

# ---------------------------------------------------------------- the animation (one seamless loop of N frames)
def env(f, a, b):          # 0 before a, 1 after b, smooth between
    return smooth((f - a) / max(1e-6, b - a))
def spring(t):             # 0 -> 1 with a small overshoot
    t = max(0.0, min(1.0, t)); return 1 - math.exp(-6 * t) * math.cos(9 * t) if t < 1 else 1.0

def curl_of(k, f):
    """How closed finger k (0..4, then 5 = the thumb) is at frame f (0..N): close in a ripple, squeeze, spring open one by one, a double wave, a breath."""
    d = (4 - k) * 2.2 if k < 5 else 11.0          # the ripple runs from the little finger to the thumb
    close = env(f, 4 + d, 22 + d)                    # 1: into the fist
    count = spring((f - (46 + (k if k < 5 else 5) * 3.2)) / 10.0)   # 1: open again, one after the other
    c = close * (1 - count)
    if f > 44: c = max(-0.12, 1 - count)            # (the overshoot of the spring bends them back a little)
    w = 0.0
    if 68 <= f <= 100:                               # a wave that rolls across the fingers twice
        ph = (f - 68) / 16.0 - (k if k < 5 else 5) * 0.14
        if 0 <= ph <= 2: w = 0.42 * math.sin(math.pi * (ph % 1.0)) ** 2
    breath = 0.25 * math.sin(math.pi * env(f, 102, 120))   # a slow half-close at the end that opens to the start pose
    squeeze = 0.06 * math.sin(math.pi * env(f, 30, 44)) if f < 46 else 0.0
    return min(1.08, c + w + breath + squeeze)

for f in range(0, N + 1):
    fr = f + 1
    # the whole hand: turns and leans, and the camera drifts round it
    yaw = 0.32 * math.sin(2 * math.pi * f / N) + 0.12 * math.sin(4 * math.pi * f / N + 0.7)
    tilt = 0.08 * math.sin(2 * math.pi * f / N + 1.3)
    root.rotation_euler = (tilt, 0.0, yaw); root.keyframe_insert("rotation_euler", frame=fr)
    root.location = (0, 0, 0.05 * math.sin(4 * math.pi * f / N)); root.keyframe_insert("location", frame=fr)
    a = 2 * math.pi * f / N
    cam.location = (2.0 * math.sin(a * 1.0 + 0.4), -6.9 + 0.8 * math.cos(a * 2.0), 0.9 + 0.35 * math.sin(a)); cam.keyframe_insert("location", frame=fr)
    spread = 1.0 - min(1.0, max(curl_of(2, f), 0.0))
    for k in range(5):
        c = curl_of(k, f)
        fan = (k - 2) * (0.07 + 0.09 * spread)       # open: the fingers fan out
        bones = FING[k]
        for j, w in enumerate((1.25, 1.55, 1.15)):
            rx = c * w
            rz = 0.0
            bones[j].rotation_euler = (rx, fan if j == 0 else 0.0, 0.0)
            bones[j].keyframe_insert("rotation_euler", frame=fr)
    ct = curl_of(5, f)
    TH[0].rotation_euler = (0.2 + 0.6 * ct, 0.75 - 0.95 * ct, 0.0); TH[0].keyframe_insert("rotation_euler", frame=fr)   # out and up when open, in over the palm when closed
    TH[1].rotation_euler = (0.35 + 0.6 * ct, 0.0, 0.0); TH[1].keyframe_insert("rotation_euler", frame=fr)
    TH[2].rotation_euler = (0.2 + 0.7 * ct, 0.0, 0.0); TH[2].keyframe_insert("rotation_euler", frame=fr)

for ob in bpy.data.objects:
    if ob.animation_data and ob.animation_data.action:
        for fc in ob.animation_data.action.fcurves:
            for kp in fc.keyframe_points: kp.interpolation = 'LINEAR'

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "six_finger_hand.blend"))

# ---------------------------------------------------------------- render
os.makedirs(OUT, exist_ok=True)
frames = ONLY if ONLY else list(range(1, N + 1))
for fr in frames:
    scene.frame_set(fr)
    r.filepath = os.path.join(OUT, "hand_%04d.png" % fr)
    bpy.ops.render.render(write_still=True)
print("done", len(frames))
