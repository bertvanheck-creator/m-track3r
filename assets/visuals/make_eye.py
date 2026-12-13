# Blender 3.3 script (run: blender -b -P make_eye.py -- <out_dir> [frames]): builds the eye of the Visual synth, animates a seamless 120-frame
# loop (24 fps) and renders it with Eevee into <out_dir>/eye_0001.png ... ; saves the_eye.blend next to this script.
# An eyeball with an iris made of shader nodes (fibres, a limbal ring, an animated pupil), two eyelids that turn about the centre of the eye, lashes.
import bpy, bmesh, math, os, sys

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = argv[0] if argv else "frames_eye"
ONLY = [int(x) for x in argv[1].split(",")] if len(argv) > 1 and argv[1] else None
HERE = os.path.dirname(os.path.abspath(__file__))
N = 120

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.frame_start, scene.frame_end = 1, N
scene.render.fps = 24

def smooth(t):
    t = max(0.0, min(1.0, t)); return t * t * (3 - 2 * t)

# ---------------------------------------------------------------- materials
def eye_material():
    m = bpy.data.materials.new("Eyeball"); m.use_nodes = True
    nt = m.node_tree; n = nt.nodes; l = nt.links
    for x in list(n): n.remove(x)
    out = n.new("ShaderNodeOutputMaterial")
    bsdf = n.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Roughness"].default_value = 0.1; bsdf.inputs["Clearcoat"].default_value = 1.0
    bsdf.inputs["Clearcoat Roughness"].default_value = 0.02; bsdf.inputs["Specular"].default_value = 0.7
    tc = n.new("ShaderNodeTexCoord")
    sep = n.new("ShaderNodeSeparateXYZ"); l.new(tc.outputs["Object"], sep.inputs[0])
    def math_node(op, a=None, b=None, va=0.0, vb=0.0):
        x = n.new("ShaderNodeMath"); x.operation = op
        if a is not None: l.new(a, x.inputs[0])
        else: x.inputs[0].default_value = va
        if b is not None: l.new(b, x.inputs[1])
        else: x.inputs[1].default_value = vb
        return x.outputs[0]
    # r: distance from the front axis (-Y), ang: the angle round it, front: the front half
    xx = math_node('MULTIPLY', sep.outputs["X"], sep.outputs["X"])
    zz = math_node('MULTIPLY', sep.outputs["Z"], sep.outputs["Z"])
    r = math_node('SQRT', math_node('ADD', xx, zz))
    ang = math_node('ARCTAN2', sep.outputs["Z"], sep.outputs["X"])
    front = math_node('LESS_THAN', sep.outputs["Y"], None, vb=0.0)
    pupil = n.new("ShaderNodeValue"); pupil.name = "Pupil"; pupil.label = "Pupil"; pupil.outputs[0].default_value = 0.15
    IR = 0.43
    iris = math_node('MULTIPLY', math_node('LESS_THAN', r, None, vb=IR), front)
    pup = math_node('MULTIPLY', math_node('LESS_THAN', r, pupil.outputs[0]), front)
    # the fibres: noise stretched along the radius
    comb = n.new("ShaderNodeCombineXYZ")
    l.new(math_node('MULTIPLY', ang, None, vb=9.0), comb.inputs[0])
    l.new(math_node('MULTIPLY', r, None, vb=7.0), comb.inputs[1])
    noise = n.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 2.6; noise.inputs["Detail"].default_value = 10.0; noise.inputs["Roughness"].default_value = 0.68
    l.new(comb.outputs[0], noise.inputs["Vector"])
    radial = math_node('DIVIDE', r, None, vb=IR)
    ramp = n.new("ShaderNodeValToRGB"); cr = ramp.color_ramp
    cr.elements[0].position = 0.42; cr.elements[0].color = (1.0, 0.6, 0.1, 1)      # gold round the pupil
    cr.elements[1].position = 1.0; cr.elements[1].color = (0.01, 0.04, 0.08, 1)     # dark at the rim (the limbal ring)
    e = cr.elements.new(0.66); e.color = (0.05, 0.72, 0.72, 1)                       # teal
    e2 = cr.elements.new(0.9); e2.color = (0.02, 0.2, 0.48, 1)
    l.new(radial, ramp.inputs["Fac"])
    fib = math_node('ADD', math_node('MULTIPLY', noise.outputs["Fac"], None, vb=1.5), None, vb=-0.25)
    irisCol = n.new("ShaderNodeMixRGB"); irisCol.blend_type = 'MULTIPLY'; irisCol.inputs[0].default_value = 1.0
    l.new(ramp.outputs["Color"], irisCol.inputs[1])
    fibRgb = n.new("ShaderNodeCombineRGB"); l.new(fib, fibRgb.inputs[0]); l.new(fib, fibRgb.inputs[1]); l.new(fib, fibRgb.inputs[2])
    l.new(fibRgb.outputs[0], irisCol.inputs[2])
    # the white with veins towards the back
    vn = n.new("ShaderNodeTexNoise"); vn.inputs["Scale"].default_value = 5.0; vn.inputs["Detail"].default_value = 12.0
    l.new(tc.outputs["Object"], vn.inputs["Vector"])
    vr = n.new("ShaderNodeValToRGB"); vc = vr.color_ramp
    vc.elements[0].position = 0.505; vc.elements[0].color = (0.88, 0.85, 0.82, 1)
    vc.elements[1].position = 0.53; vc.elements[1].color = (0.88, 0.85, 0.82, 1)
    v3 = vc.elements.new(0.517); v3.color = (0.8, 0.35, 0.36, 1)
    l.new(vn.outputs["Fac"], vr.inputs["Fac"])
    mix1 = n.new("ShaderNodeMixRGB"); l.new(iris, mix1.inputs[0]); l.new(vr.outputs["Color"], mix1.inputs[1]); l.new(irisCol.outputs[0], mix1.inputs[2])
    mix2 = n.new("ShaderNodeMixRGB"); l.new(pup, mix2.inputs[0]); l.new(mix1.outputs[0], mix2.inputs[1]); mix2.inputs[2].default_value = (0.0, 0.0, 0.0, 1)
    l.new(mix2.outputs[0], bsdf.inputs["Base Color"])
    # the iris glows a little
    emis = n.new("ShaderNodeEmission"); l.new(irisCol.outputs[0], emis.inputs["Color"])
    l.new(math_node('MULTIPLY', math_node('SUBTRACT', iris, pup), None, vb=1.6), emis.inputs["Strength"])
    add = n.new("ShaderNodeAddShader"); l.new(bsdf.outputs[0], add.inputs[0]); l.new(emis.outputs[0], add.inputs[1])
    l.new(add.outputs[0], out.inputs[0])
    return m, pupil

def skin_material():
    m = bpy.data.materials.new("Lid skin"); m.use_nodes = True
    nt = m.node_tree; n = nt.nodes; l = nt.links
    for x in list(n): n.remove(x)
    out = n.new("ShaderNodeOutputMaterial")
    bsdf = n.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.26, 0.26, 0.32, 1)
    bsdf.inputs["Subsurface"].default_value = 0.12; bsdf.inputs["Subsurface Color"].default_value = (0.95, 0.55, 0.6, 1)
    bsdf.inputs["Roughness"].default_value = 0.3; bsdf.inputs["Specular"].default_value = 0.6; bsdf.inputs["Clearcoat"].default_value = 0.3
    tex = n.new("ShaderNodeTexNoise"); tex.inputs["Scale"].default_value = 60.0; tex.inputs["Detail"].default_value = 6.0
    bump = n.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = 0.1; bump.inputs["Distance"].default_value = 0.02
    l.new(tex.outputs["Fac"], bump.inputs["Height"]); l.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    lw = n.new("ShaderNodeLayerWeight"); lw.inputs["Blend"].default_value = 0.35
    ramp = n.new("ShaderNodeValToRGB"); cr = ramp.color_ramp
    cr.elements[0].color = (0.0, 0.9, 1.0, 1); cr.elements[1].color = (1.0, 0.1, 0.8, 1)
    e = cr.elements.new(0.5); e.color = (0.4, 0.2, 1.0, 1)
    l.new(lw.outputs["Facing"], ramp.inputs["Fac"])
    emis = n.new("ShaderNodeEmission"); l.new(ramp.outputs["Color"], emis.inputs["Color"])
    pw = n.new("ShaderNodeMath"); pw.operation = 'POWER'; pw.inputs[1].default_value = 3.0; l.new(lw.outputs["Fresnel"], pw.inputs[0])
    mul = n.new("ShaderNodeMath"); mul.operation = 'MULTIPLY'; mul.inputs[1].default_value = 9.0
    l.new(pw.outputs[0], mul.inputs[0]); l.new(mul.outputs[0], emis.inputs["Strength"])
    add = n.new("ShaderNodeAddShader"); l.new(bsdf.outputs[0], add.inputs[0]); l.new(emis.outputs[0], add.inputs[1])
    l.new(add.outputs[0], out.inputs[0])
    return m

EYE, PUPIL = eye_material()
SKIN = skin_material()
LASH = bpy.data.materials.new("Lash"); LASH.use_nodes = True
LASH.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.02, 0.02, 0.03, 1)
LASH.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.35

# ---------------------------------------------------------------- the eye
root = bpy.data.objects.new("Eye", None); scene.collection.objects.link(root)
bpy.ops.mesh.primitive_uv_sphere_add(radius=1.0, segments=96, ring_count=48)
ball = bpy.context.active_object; ball.name = "Eyeball"; bpy.ops.object.shade_smooth()
ball.data.materials.append(EYE); ball.parent = root

def lid(name, upper):
    """A shell over the top (or the bottom) and the front of the eye; it opens by turning about the centre of the eye."""
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=96, v_segments=48, radius=1.05)
    gone = [v for v in bm.verts if (v.co.z < -0.002 if upper else v.co.z > 0.002) or v.co.y > 0.55]
    bmesh.ops.delete(bm, geom=gone, context='VERTS')
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = True
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob)
    so = ob.modifiers.new("thick", 'SOLIDIFY'); so.thickness = 0.09; so.offset = 1.0; so.use_even_offset = True
    ss = ob.modifiers.new("smooth", 'SUBSURF'); ss.levels = 2; ss.render_levels = 3
    ob.data.materials.append(SKIN); ob.parent = root
    return ob
UP, LO = lid("Upper lid", True), lid("Lower lid", False)

W, HU, HL = 1.04, 0.64, 0.5
def face_y(x, z):
    """The skin: it hugs the eyeball at the edge of the opening and bulges into a brow above and a cheek below."""
    hz = HU if z > 0 else HL
    rho = math.sqrt((x / W) ** 2 + (z / hz) ** 2)
    near = -math.sqrt(max(0.0, 1.14 ** 2 - x * x - z * z)) - 0.02    # (in front of the lids: they only show inside the opening)
    far = -1.22 + 0.05 * x * x + 0.04 * z * z
    t = smooth((rho - 1.0) / 0.75)
    y = near + (far - near) * t
    y -= 0.1 * math.exp(-((rho - 1.1) / 0.09) ** 2)                                  # the puffy rim of the lids
    if z > 0: y += 0.05 * math.exp(-((rho - 1.55) / 0.08) ** 2)                      # the crease above the eye
    y -= 0.28 * math.exp(-((z - 1.25) / 0.38) ** 2) * math.exp(-(x / 2.3) ** 2)      # the brow
    y -= 0.12 * math.exp(-((z + 1.2) / 0.45) ** 2) * math.exp(-((x - 0.3) / 1.6) ** 2)   # the cheek
    return y
# rings round the opening, from its edge out to a wide oval: a smooth edge, and fine detail where it matters
bm = bmesh.new()
U, V = 256, 56
rows = []
for j in range(V + 1):
    v = (j / V) ** 1.7
    row = []
    for i in range(U):
        u = 2 * math.pi * i / U
        hz = HU if math.sin(u) > 0 else HL
        rx, rz = W * math.cos(u), hz * math.sin(u)
        ox, oz = 4.4 * math.cos(u), 2.9 * math.sin(u)
        x, z = rx + (ox - rx) * v, rz + (oz - rz) * v
        row.append(bm.verts.new((x, face_y(x, z), z)))
    rows.append(row)
for j in range(V):
    for i in range(U):
        bm.faces.new((rows[j][i], rows[j][(i + 1) % U], rows[j + 1][(i + 1) % U], rows[j + 1][i]))
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
me = bpy.data.meshes.new("Face"); bm.to_mesh(me); bm.free()
for p in me.polygons: p.use_smooth = True
face = bpy.data.objects.new("Face", me); scene.collection.objects.link(face)
ss = face.modifiers.new("smooth", 'SUBSURF'); ss.levels = 1; ss.render_levels = 1
FACE = SKIN.copy(); FACE.name = "Face skin"
fb = FACE.node_tree.nodes["Principled BSDF"]
fb.inputs["Base Color"].default_value = (0.09, 0.09, 0.12, 1); fb.inputs["Subsurface"].default_value = 0.0
fb.inputs["Specular"].default_value = 0.35; fb.inputs["Clearcoat"].default_value = 0.08; fb.inputs["Roughness"].default_value = 0.5
for nd in FACE.node_tree.nodes:
    if nd.type == 'MATH' and nd.operation == 'MULTIPLY': nd.inputs[1].default_value = 5.0
face.data.materials.append(FACE); face.parent = root

def lashes(parent, count, length, down):
    for i in range(count):
        t = i / (count - 1)
        phi = 0.32 + (math.pi - 0.64) * t
        edge = 1.0 - 0.5 * abs(2 * t - 1) ** 2          # longer in the middle
        rr = 1.12
        x, y = rr * math.cos(phi), -rr * math.sin(phi)
        ox, oy = math.cos(phi), -math.sin(phi)
        L = length * (0.55 + 0.45 * edge)
        s = -1 if down else 1
        pts = [(x, y, -0.01 * s), (x + ox * L * 0.5, y + oy * L * 0.5, -0.42 * s * L), (x + ox * L * 0.85, y + oy * L * 0.85, -0.08 * s * L)]   # out and down, the tip curls up
        cu = bpy.data.curves.new(f"lash{i}", 'CURVE'); cu.dimensions = '3D'
        cu.bevel_depth = 0.011; cu.bevel_resolution = 2
        sp = cu.splines.new('NURBS'); sp.points.add(len(pts) - 1); sp.order_u = 3; sp.use_endpoint_u = True
        for k, p in enumerate(pts):
            sp.points[k].co = (p[0], p[1], p[2], 1.0); sp.points[k].radius = (1.0, 0.65, 0.12)[k]
        ob = bpy.data.objects.new(f"Lash {'low' if down else 'up'} {i}", cu); scene.collection.objects.link(ob)
        ob.data.materials.append(LASH); ob.parent = parent
lashes(UP, 44, 0.26, False)
lashes(LO, 26, 0.13, True)

# ---------------------------------------------------------------- camera, lights, world
cd = bpy.data.cameras.new("Camera"); cd.lens = 50; cd.dof.use_dof = True; cd.dof.aperture_fstop = 4.0
cam = bpy.data.objects.new("Camera", cd); scene.collection.objects.link(cam); scene.camera = cam
look = bpy.data.objects.new("Look", None); scene.collection.objects.link(look); look.location = (0, 0, 0.05)
tcn = cam.constraints.new('TRACK_TO'); tcn.target = look; tcn.track_axis = 'TRACK_NEGATIVE_Z'; tcn.up_axis = 'UP_Y'
cd.dof.focus_object = look

def light(name, kind, loc, energy, color, size=1.0):
    d = bpy.data.lights.new(name, kind); d.energy = energy; d.color = color
    if kind == 'AREA': d.size = size
    o = bpy.data.objects.new(name, d); scene.collection.objects.link(o); o.location = loc
    c = o.constraints.new('TRACK_TO'); c.target = look; c.track_axis = 'TRACK_NEGATIVE_Z'; c.up_axis = 'UP_Y'
    return o
key = light("Key", 'AREA', (-2.5, -4.5, 3.0), 120, (1.0, 0.95, 0.9), 0.8)  # also the bright point mirrored in the eye
key.data.shape = 'DISK'
light("Rim cyan", 'AREA', (-4.0, 3.0, 2.0), 700, (0.2, 0.85, 1.0), 1.5)
light("Rim magenta", 'AREA', (4.0, 3.0, -1.0), 700, (1.0, 0.2, 0.8), 1.5)
light("Fill", 'AREA', (3.0, -4.0, -2.0), 40, (0.5, 0.55, 1.0), 4.0)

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
def env(f, a, b): return smooth((f - a) / max(1e-6, b - a))
def keys(f, pts):
    """A value from (frame, value) points with smooth steps between them (a quick move with a hold: a saccade)."""
    if f <= pts[0][0]: return pts[0][1]
    for (fa, va), (fb, vb) in zip(pts, pts[1:]):
        if f <= fb: return va + (vb - va) * smooth((f - fa) / max(1e-6, fb - fa))
    return pts[-1][1]

# how open: 0 shut, 1 open, 1.35 wide (frames 0..120; 0 and 120 are the same)
OPEN = [(0, 0.0), (6, 0.05), (20, 0.95), (40, 1.0), (43, 0.0), (47, 1.05), (70, 1.0), (74, 0.42), (84, 0.45), (88, 1.38), (96, 1.25), (104, 1.0), (114, 0.15), (120, 0.0)]
# where it looks: (left/right, up/down) in radians
GX = [(0, 0.0), (18, 0.0), (21, 0.45), (26, 0.45), (28, -0.35), (33, -0.35), (35, 0.1), (40, 0.1), (48, 0.0), (70, 0.0), (73, -0.5), (82, -0.5), (85, 0.0), (120, 0.0)]
GZ = [(0, 0.0), (18, 0.0), (21, 0.12), (26, 0.12), (28, 0.28), (33, 0.28), (35, -0.25), (40, -0.25), (48, 0.0), (70, 0.0), (73, -0.05), (82, -0.05), (85, 0.05), (100, 0.0), (120, 0.0)]
PUP = [(0, 0.24), (20, 0.24), (26, 0.13), (48, 0.14), (62, 0.31), (70, 0.27), (86, 0.1), (98, 0.18), (120, 0.24)]
DOLLY = [(0, 0.0), (48, 0.0), (64, 1.0), (72, 1.0), (84, 0.0), (120, 0.0)]

for f in range(0, N + 1):
    fr = f + 1
    o = keys(f, OPEN)
    UP.rotation_euler = (0.05 - 0.78 * o, 0, 0); UP.keyframe_insert("rotation_euler", frame=fr)     # (turning it up opens it)
    LO.rotation_euler = (-0.05 + 0.4 * min(o, 1.15), 0, 0); LO.keyframe_insert("rotation_euler", frame=fr)
    ball.rotation_euler = (keys(f, GZ), 0.0, keys(f, GX)); ball.keyframe_insert("rotation_euler", frame=fr)
    PUPIL.outputs[0].default_value = keys(f, PUP); PUPIL.outputs[0].keyframe_insert("default_value", frame=fr)
    d = keys(f, DOLLY)
    a = 2 * math.pi * f / N
    cam.location = (0.7 * math.sin(a) * (1 - d), -6.2 + 3.3 * d, 0.35 * math.sin(2 * a) * (1 - d) + 0.12 * d); cam.keyframe_insert("location", frame=fr)
    look.location = (0.0, -0.4 * d, 0.05 * (1 - d)); look.keyframe_insert("location", frame=fr)
    root.rotation_euler = (0.06 * math.sin(a + 0.5), 0.0, 0.1 * math.sin(a)); root.keyframe_insert("rotation_euler", frame=fr)

for ob in bpy.data.objects:
    if ob.animation_data and ob.animation_data.action:
        for fc in ob.animation_data.action.fcurves:
            for kp in fc.keyframe_points: kp.interpolation = 'LINEAR'

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "the_eye.blend"))

os.makedirs(OUT, exist_ok=True)
frames = ONLY if ONLY else list(range(1, N + 1))
for fr in frames:
    scene.frame_set(fr)
    r.filepath = os.path.join(OUT, "eye_%04d.png" % fr)
    bpy.ops.render.render(write_still=True)
print("done", len(frames))
