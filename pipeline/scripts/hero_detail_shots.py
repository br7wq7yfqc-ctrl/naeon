"""Detail renders of an exported rigged hero GLB (Blender headless):
hands (claws), feet/soles from below, run cycle side frames.
Usage: Blender -b --python hero_detail_shots.py -- <hero.glb> <out_dir> <prefix>
"""
import bpy, sys, os, math
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:]
src, out, pre = argv[0], argv[1], argv[2]
os.makedirs(out, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
for o in list(sc.objects):
    if o.type == "MESH" and o.find_armature() is None and not o.name.startswith("eye_"):
        bpy.data.objects.remove(o, do_unlink=True)
arm = next(o for o in sc.objects if o.type == "ARMATURE")
for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
    try: sc.render.engine = eng; break
    except TypeError: pass
sc.render.resolution_x, sc.render.resolution_y = 900, 900
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.12, 0.13, 0.16, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
try: sc.view_settings.view_transform = "AgX"
except Exception: pass
for nm, rot, e in (("k", (0.9, 0, 0.6), 3.0), ("f", (1.2, 0, -2.2), 1.2), ("b", (2.6, 0, 3.1), 1.0)):
    L = bpy.data.objects.new(nm, bpy.data.lights.new(nm, "SUN")); L.data.energy = e
    L.rotation_euler = rot; sc.collection.objects.link(L)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam

def shot(fn, loc, tgt, lens=85, ortho=0.0):
    cam.data.type = "ORTHO" if ortho else "PERSP"
    if ortho: cam.data.ortho_scale = ortho
    cam.data.lens = lens; cam.location = Vector(loc)
    cam.rotation_euler = (Vector(tgt) - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = os.path.join(out, f"{pre}_{fn}.png"); bpy.ops.render.render(write_still=True)

def bpos(n):
    b = arm.pose.bones[n]; return arm.matrix_world @ b.head
arm.data.pose_position = "REST"; bpy.context.view_layer.update()
hc = arm.matrix_world @ arm.pose.bones["mixamorig:Head"].head
shot("face_34", hc + Vector((0.42, -0.55, 0.08)), hc + Vector((0, -0.07, 0.06)), lens=85)
shot("nose", hc + Vector((0.10, -0.55, -0.02)), hc + Vector((0, -0.19, -0.01)), lens=100)
shot("torso", hc + Vector((0.3, -1.4, -0.35)), hc + Vector((0, 0, -0.4)), lens=60)
for side in ("Right", "Left"):
    hp = bpos(f"mixamorig:{side}HandMiddle2")
    s = 1 if hp.x > 0 else -1
    shot(f"hand_{side.lower()}", hp + Vector((s * 0.25, -0.45, 0.05)), hp, lens=85)
fp = (bpos("mixamorig:RightToeBase") + bpos("mixamorig:LeftToeBase")) / 2
shot("feet_front", fp + Vector((0.25, -0.9, 0.25)), fp + Vector((0, 0, 0.03)), lens=85)
shot("soles", fp + Vector((0, 0.15, -0.9)), fp + Vector((0, 0.08, 0.0)), lens=50)
arm.data.pose_position = "POSE"
act = bpy.data.actions.get("run")
if act:
    ad = arm.animation_data or arm.animation_data_create()
    for t in list(ad.nla_tracks): t.mute = True
    ad.action = act
    if hasattr(ad, "action_slot") and getattr(act, "slots", None) and len(act.slots):
        ad.action_slot = act.slots[0]
    f0, f1 = act.frame_range
    for i, f in enumerate([f0, f0 + (f1 - f0) * 0.25, f0 + (f1 - f0) * 0.5, f0 + (f1 - f0) * 0.75]):
        sc.frame_set(int(f))
        shot(f"run_side_{i}", (3.2, 0, 0.95), (0, 0, 0.95), ortho=2.3)
    sc.frame_set(int(f0))
    shot("run_34", (2.2, -2.4, 1.3), (0, 0, 0.9), lens=50)
print("DETAIL_SHOTS_DONE")
