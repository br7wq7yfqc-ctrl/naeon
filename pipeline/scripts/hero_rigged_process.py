"""NAEON rigged hero processing (Blender headless) for Tripo v3 rig+retarget GLBs.
Usage: Blender -b --python hero_rigged_process.py -- <in.glb> <name> <height_m> <out_dir> <render_dir> [lod1_tris] [hero_cfg.json]
hero_cfg.json: eye params (hero_eyes.py) and optional "lean_fix" (hero_anim_fix.py).
Keeps armature, skin weights and all actions. Scales/orients via the armature root transform
(animation curves untouched), origin at feet centre, character faces -Y in Blender (= +Z in glTF/Godot).
Exports <name>_lod0.glb (source mesh, textures <=4096) and <name>_lod1.glb (decimated, weights kept, textures <=2048),
plus Eevee renders: front/side/back/face close-up and an animation frame.
"""
import bpy, sys, os, math, json
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index("--") + 1:]
src, name, height, out_dir, render_dir = argv[0], argv[1], float(argv[2]), argv[3], argv[4]
LOD1 = int(argv[5]) if len(argv) > 5 else 15000
EYES_CFG = argv[6] if len(argv) > 6 else ""
# edited textures would otherwise be re-packed as PNG (LOD0 17.8 -> 38.6 MB); JPEG q90 keeps them close to the Tripo source size
IMG_FMT = os.environ.get("HERO_IMG_FMT", "JPEG"); IMG_Q = int(os.environ.get("HERO_IMG_Q", "90"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == "ARMATURE")
meshes = [o for o in sc.objects if o.type == "MESH" and o.find_armature() == arm]
for o in list(sc.objects):
    if o.type == "MESH" and o not in meshes:
        bpy.data.objects.remove(o, do_unlink=True)  # bone custom shapes (Icosphere)
for b in arm.pose.bones:
    b.custom_shape = None
obj = meshes[0]
actions = sorted(a.name for a in bpy.data.actions)

def action_fcurves(a):
    fcs = list(getattr(a, "fcurves", []) or [])
    if not fcs and hasattr(a, "layers"):
        for l in a.layers:
            for st in l.strips:
                for cb in st.channelbags:
                    fcs += list(cb.fcurves)
    return fcs

# Tripo in-place retarget can leave a constant horizontal Hips offset (e.g. run shifted ~0.5 body heights).
# Re-centre Hips horizontal location (local X/Z of the Y-up hip bone) to zero mean; keep vertical bob.
root_fix = {}
for a in bpy.data.actions:
    for f in action_fcurves(a):
        if f.data_path.endswith('"].location') and "Hips" in f.data_path and f.array_index in (0, 2):
            ks = f.keyframe_points
            if not len(ks): continue
            mean = sum(k.co[1] for k in ks) / len(ks)
            for k in ks:
                k.co[1] -= mean; k.handle_left[1] -= mean; k.handle_right[1] -= mean
            f.update()
            root_fix[f"{a.name}[{f.array_index}]"] = round(mean, 4)

def tri_count(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)

def world_verts():
    arm.data.pose_position = "REST"
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    ev = obj.evaluated_get(dg)
    me = ev.to_mesh()
    pts = [ev.matrix_world @ v.co for v in me.vertices]
    ev.to_mesh_clear()
    arm.data.pose_position = "POSE"
    return pts

pts = world_verts()
zmin = min(p.z for p in pts); zmax = max(p.z for p in pts); H = zmax - zmin
body = [p for p in pts if zmin + 0.3 * H < p.z < zmin + 0.7 * H]
c_body = sum(body, Vector()) / len(body)
head = [p for p in pts if p.z > zmin + 0.86 * H]
c_head = sum(head, Vector()) / len(head)
# muzzle = head vertex farthest horizontally from the head centre at snout height
snout = [p for p in pts if zmin + 0.86 * H < p.z < zmin + 0.93 * H]
tip = max(snout, key=lambda p: Vector((p.x - c_head.x, p.y - c_head.y)).length)
fwd = Vector((tip.x - c_head.x, tip.y - c_head.y, 0)).normalized()
yaw = math.atan2(fwd.y, fwd.x)  # current facing angle
rot = -math.pi / 2 - yaw          # rotate so facing becomes -Y
rot = round(rot / (math.pi / 2)) * (math.pi / 2)  # snap to 90 deg (Tripo outputs are axis-aligned)
_rc = json.load(open(EYES_CFG)).get("facing_rot_deg") if EYES_CFG else None
if _rc is not None:   # snout detection fails with wings / swords / flat cat faces -> fixed rotation from the hero cfg
    rot = math.radians(_rc)
s = height / H
R = Matrix.Rotation(rot, 4, "Z")
arm.matrix_world = Matrix.Scale(s, 4) @ R @ arm.matrix_world
bpy.context.view_layer.update()
pts = world_verts()
mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
arm.location -= Vector(((mn.x + mx.x) / 2, (mn.y + mx.y) / 2, mn.z))
bpy.context.view_layer.update()
pts = world_verts()
mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))

for m in bpy.data.materials:
    if not m.use_nodes: continue
    for n in m.node_tree.nodes:
        if n.type == "BSDF_PRINCIPLED":
            a = n.inputs["Alpha"]
            for l in list(a.links): m.node_tree.links.remove(l)
            a.default_value = 1.0
    try: m.blend_method = "OPAQUE"
    except Exception: pass

def limit_tex(mx_px):
    for img in bpy.data.images:
        if max(img.size) > mx_px:
            f = mx_px / max(img.size)
            img.scale(int(img.size[0] * f), int(img.size[1] * f)); img.pack()

info = {"name": name, "height_m": height, "facing_yaw_in_deg": round(math.degrees(yaw), 1), "rot_applied_deg": round(math.degrees(rot), 1),
        "scale": round(s, 4), "bones": len(arm.data.bones), "actions": actions, "src_tris": tri_count(obj),
        "dims_m": [round(mx.x - mn.x, 3), round(mx.y - mn.y, 3), round(mx.z - mn.z, 3)],
        "vertex_groups": len(obj.vertex_groups), "hips_recentre": root_fix}

def export(path):
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True); obj.select_set(True); bpy.context.view_layer.objects.active = arm
    for o in bpy.context.scene.objects:
        if o.name.startswith("eye_") or o.name.startswith("cover_plate"): o.select_set(True)
    for a in bpy.data.actions: a.use_fake_user = True
    # sampled export bakes the *evaluated* pose: in REST mode every action would export flat (bug seen 2026-11-29)
    arm.data.pose_position = "POSE"
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=False, export_skins=True, export_animations=True,
                              export_animation_mode="ACTIONS", export_image_format=IMG_FMT, export_image_quality=IMG_Q,
                              export_force_sampling=True,
                              **({"export_vertex_color": "ACTIVE", "export_active_vertex_color_when_no_material": True}
                                 if obj.data.color_attributes.get("fur") else {}))

os.makedirs(out_dir, exist_ok=True); os.makedirs(render_dir, exist_ok=True)
limit_tex(4096)
if arm.animation_data: arm.animation_data.action = None

# ---------- renders ----------
for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
    try: sc.render.engine = eng; break
    except TypeError: pass
sc.render.resolution_x, sc.render.resolution_y = 1024, 1280
try: sc.eevee.use_raytracing = True      # cornea refraction in Eevee Next
except Exception: pass
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.06, 0.08, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
try: sc.view_settings.view_transform = "AgX"
except Exception: pass
h = height
cam_d = bpy.data.cameras.new("cam")
cam = bpy.data.objects.new("cam", cam_d); sc.collection.objects.link(cam); sc.camera = cam
lights = []
def light(n, loc, e, col=(1, 1, 1), size=1.5, target=Vector((0, 0, h * 0.5))):
    L = bpy.data.lights.new(n, "AREA"); L.energy = e * h * h; L.color = col; L.size = size
    o = bpy.data.objects.new(n, L); sc.collection.objects.link(o); o.location = loc
    o.rotation_euler = (target - Vector(loc)).to_track_quat("-Z", "Y").to_euler(); lights.append(o)
light("key", (h * 1.2, -h * 1.8, h * 1.5), 90)
light("fill", (-h * 1.6, -h * 1.0, h * 0.8), 30, (0.8, 0.9, 1.0))
light("rim", (0, h * 1.8, h * 1.4), 110, (0.4, 0.8, 1.0))
light("back2", (-h * 1.2, h * 1.6, h * 1.2), 50)
import bmesh
pl = bpy.data.meshes.new("floor"); fo = bpy.data.objects.new("floor", pl); sc.collection.objects.link(fo)
bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=h * 3); bm.to_mesh(pl); bm.free()
mat = bpy.data.materials.new("floorm"); mat.use_nodes = True
mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.08, 0.09, 0.1, 1)
pl.materials.append(mat)

def shot(fname, loc, target, lens=70):
    cam_d.lens = lens
    cam.location = Vector(loc)
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = os.path.join(render_dir, fname)
    bpy.ops.render.render(write_still=True)

def eye_target():
    """(|x|, y, z) of the eye surface from the hero cfg eye centres (front-most vertex near them, rest pose)."""
    if not HCFG.get("eyes"): return 0.047 * h / 1.85, -0.08 * h / 1.85, h * 0.908
    ex = sum(abs(e[0]) for e in HCFG["eyes"]) / 2; ez = sum(e[1] for e in HCFG["eyes"]) / 2
    pts = world_verts()
    near = [p.y for p in pts if abs(abs(p.x) - ex) < 0.012 and abs(p.z - ez) < 0.012]
    print("EYE_TARGET", round(ex, 4), round(min(near), 4) if near else None, round(ez, 4), len(near))
    return ex, (min(near) if near else -0.08), ez


def face_shots(tag):
    arm.data.pose_position = "REST"
    hc = Vector((0, -0.06, h * 0.905))
    shot(f"{name}_face_front{tag}.png", (0, -h * 0.55, h * 0.905), hc, lens=100)
    shot(f"{name}_face_34{tag}.png", (h * 0.36, -h * 0.42, h * 0.91), hc, lens=100)
    shot(f"{name}_face_profile{tag}.png", (h * 0.55, -0.06, h * 0.905), hc, lens=100)
    shot(f"{name}_face_34L{tag}.png", (-h * 0.36, -h * 0.42, h * 0.91), hc, lens=100)
    shot(f"{name}_face_profileL{tag}.png", (-h * 0.55, -0.06, h * 0.905), hc, lens=100)
    ex, ey, ez = eye_target(); k = h / 1.85        # per-hero eye framing (egida offsets scaled by height)
    arm.data.pose_position = "REST"; bpy.context.view_layer.update()   # world_verts() leaves POSE on
    for sx, sfx in ((1, ""), (-1, "_L")):
        shot(f"{name}_eye_macro{sfx}{tag}.png", (sx * (ex + 0.138 * k), ey - 0.475 * k, ez + 0.013 * k), (sx * (ex - 0.017 * k), ey - 0.01, ez), lens=100)
    for sx, sfx in ((1, ""), (-1, "L")):
        shot(f"{name}_eye_profile{sfx}{tag}.png", (sx * (ex + 0.508 * k), ey - 0.02 * k, ez), (sx * (ex + 0.003), ey - 0.02 * k, ez), lens=100)
    shot(f"{name}_eyes_front_macro{tag}.png", (0, ey - 0.01 - 0.65 * k, ez), (0, ey - 0.01, ez), lens=135)
    nt = (info.get("nose") or {}).get("tip") or (0.0, ey - 0.11 * k, ez - 0.078 * k)
    shot(f"{name}_nose_macro{tag}.png", (nt[0] + 0.111 * k, nt[1] - 0.365 * k, nt[2] + 0.035 * k), tuple(nt), lens=100)

HCFG = json.load(open(EYES_CFG)) if EYES_CFG else {}
if HCFG.get("lean_fix"):
    import hero_anim_fix
    for t in (arm.animation_data.nla_tracks if arm.animation_data else []): t.mute = True
    info["lean_fix"] = hero_anim_fix.lean_fix(arm, HCFG["lean_fix"])
    if arm.animation_data: arm.animation_data.action = None
if HCFG.get("smooth_regions"):   # geometry relax before eyes are built (e.g. avian face feather flaps)
    import hero_decal
    info["smooth_regions"] = hero_decal.smooth_regions(obj, HCFG["smooth_regions"])
protect = set()
eye_objs = []
if HCFG.get("eyes"):
    import hero_eyes
    face_shots("_before")
    protect, rep_eyes = hero_eyes.add_eyes(obj, arm, HCFG)
    info["eyes"] = rep_eyes
    eye_objs = [o for o in sc.objects if o.name.startswith("eye_")]
if HCFG.get("nose") is not None:
    import hero_nose
    p_n, info["nose"] = hero_nose.add_nose(obj, HCFG)
    protect = set(protect) | p_n
if HCFG.get("wings"):
    import hero_wings
    info["wings"] = hero_wings.add_wings(obj, arm, HCFG)
    info["wings"]["anim"] = hero_wings.animate_wings(arm, HCFG)
if HCFG.get("eyes") or HCFG.get("nose") is not None:
    face_shots("_after")
if os.environ.get("HERO_PREVIEW"):   # quick iteration: face renders only, no export
    if os.environ.get("HERO_SAVE_BLEND"): bpy.ops.wm.save_as_mainfile(filepath=os.environ["HERO_SAVE_BLEND"])
    print("HERO_INFO " + json.dumps(info)); sys.exit(0)
if HCFG.get("fur_mask") is not None:
    import hero_fur_mask
    info["fur_mask"] = hero_fur_mask.add_fur_mask(obj, HCFG)
if HCFG.get("matte"):   # plastic-looking fur: raise roughness on non-metal texels of the ORM map
    import numpy as _np
    _mc = HCFG["matte"]
    for _im in [i for i in bpy.data.images if i.name.lower().startswith("orm")]:
        _W, _H = _im.size; _a = _np.array(_im.pixels[:], _np.float32).reshape(_H, _W, 4)
        _m = _a[..., 2] < _mc.get("metal_max", 0.3)
        _a[..., 1] = _np.where(_m, _np.maximum(_a[..., 1], _mc.get("rough_min", 0.8)), _a[..., 1])
        _im.pixels[:] = _a.ravel(); _im.pack()
        info.setdefault("matte", {})[_im.name] = float(_m.mean())
if HCFG.get("decal_erase"):
    import hero_decal
    info["decal_erase"] = hero_decal.erase(obj, arm, HCFG["decal_erase"])
if HCFG.get("rough_regions"):
    import hero_decal
    info["rough_regions"] = hero_decal.rough_regions(obj, arm, HCFG["rough_regions"])
if HCFG.get("spec_level") is not None:   # KHR_materials_specular on the Tripo material only (eyes keep their highlight)
    for _m in bpy.data.materials:
        if _m.use_nodes and _m.name.startswith("tripo_material"):
            for _n in _m.node_tree.nodes:
                if _n.type == "BSDF_PRINCIPLED" and "Specular IOR Level" in _n.inputs: _n.inputs["Specular IOR Level"].default_value = HCFG["spec_level"]
    info["spec_level"] = HCFG["spec_level"]
if HCFG.get("fur_matte") or HCFG.get("tone_erase"):
    import hero_decal
    if HCFG.get("fur_matte"): info["fur_matte"] = hero_decal.fur_matte(obj, HCFG["fur_matte"], arm)
    if HCFG.get("tone_erase"): info["tone_erase"] = hero_decal.tone_erase(obj, arm, HCFG["tone_erase"])
if HCFG.get("cover_plate"):
    import hero_decal
    info["cover_plate"] = hero_decal.cover_plate(obj, arm, HCFG["cover_plate"])
if HCFG.get("eyes"):
    hero_eyes.finalize_for_export()
export(os.path.join(out_dir, f"{name}_lod0.glb"))
arm.data.pose_position = "REST"
mid = (0, 0, h * 0.5); d = h * 2.6
shot(f"{name}_front.png", (0, -d, h * 0.55), mid)
shot(f"{name}_side.png", (d, 0, h * 0.55), mid)
shot(f"{name}_back.png", (0, d, h * 0.55), mid)
shot(f"{name}_threequarter.png", (d * 0.6, -d * 0.8, h * 0.6), mid)
headc = (0, 0, h * 0.9)
shot(f"{name}_face.png", (h * 0.12, -h * 0.75, h * 0.92), headc, lens=85)
shot(f"{name}_face_side.png", (h * 0.75, -h * 0.1, h * 0.92), headc, lens=85)
shot(f"{name}_torso.png", (h * 0.15, -h * 1.1, h * 0.68), (0, 0, h * 0.66), lens=70)
arm.data.pose_position = "POSE"
if arm.animation_data is None: arm.animation_data_create()
for an in ("walk", "run", "idle"):
    act = bpy.data.actions.get(an)
    if act:
        arm.animation_data.action = act
        f0, f1 = act.frame_range
        sc.frame_set(int((f0 + f1) / 2))
        shot(f"{name}_anim_{an}.png", (d * 0.6, -d * 0.8, h * 0.6), mid)
arm.animation_data.action = None
sc.frame_set(0)
bpy.data.objects.remove(fo, do_unlink=True)
for o in lights: bpy.data.objects.remove(o, do_unlink=True)
bpy.data.objects.remove(cam, do_unlink=True)

# ---------- LOD1 ----------
bpy.context.view_layer.objects.active = obj
m = obj.modifiers.new("dec", "DECIMATE"); m.ratio = LOD1 / tri_count(obj)
# protect claws (distal finger/toe segments) and keep fingers fuller; eyelids fully protected
FINGERS = ("Thumb", "Index", "Middle", "Ring", "Pinky")
claw_w = {}
for g in obj.vertex_groups:
    n = g.name.split(":")[-1]
    if any(f in n for f in FINGERS) and "Hand" in n:
        claw_w[g.index] = 0.0 if n[-1] in "34" else 0.25
    elif "Toe" in n:
        claw_w[g.index] = 0.0
mask = [1.0] * len(obj.data.vertices)
for v in obj.data.vertices:
    for ge in v.groups:
        if ge.group in claw_w and ge.weight > 0.35:
            mask[v.index] = min(mask[v.index], claw_w[ge.group])
for i in protect: mask[i] = 0.0
info["decimate_protected_verts"] = sum(1 for x in mask if x == 0.0)
if True:
    vg = obj.vertex_groups.new(name="decimate_mask")
    for wv in (0.0, 0.25, 1.0):
        vg.add([i for i, x in enumerate(mask) if x == wv], wv, "REPLACE")
    m.vertex_group = "decimate_mask"; m.vertex_group_factor = 10.0
bpy.ops.object.modifier_move_to_index(modifier=m.name, index=0)
bpy.ops.object.modifier_apply(modifier=m.name)
info["lod1_tris"] = tri_count(obj)
obj.vertex_groups.remove(obj.vertex_groups["decimate_mask"])
info["lod1_vertex_groups"] = len(obj.vertex_groups)
if HCFG.get("cover_plate"):
    for o in list(bpy.context.scene.objects):
        if o.name.startswith("cover_plate") and o.type == "MESH":
            bpy.context.view_layer.objects.active = o
            md = o.modifiers.new("dec", "DECIMATE"); md.ratio = float(HCFG["cover_plate"].get("lod1_ratio", 0.4))
            bpy.ops.object.modifier_apply(modifier=md.name)
            info["cover_plate_lod1_tris"] = sum(len(p.vertices) - 2 for p in o.data.polygons)
limit_tex(2048)
export(os.path.join(out_dir, f"{name}_lod1.glb"))
print("HERO_INFO " + json.dumps(info))
