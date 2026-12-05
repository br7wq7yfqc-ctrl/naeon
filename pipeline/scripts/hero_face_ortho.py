"""Orthographic front/right face renders of a processed hero LOD0 (rest pose) with a known pixel->metre mapping,
to place the eyes for hero_<name>.json. Usage: Blender -b --python hero_face_ortho.py -- <lod0.glb> <out_prefix>
Prints FACE_MAP {"cx","cy","cz","scale","res"}: x = cx + (px/res - .5)*scale, z = cz - (py/res - .5)*scale (front);
right view: y = cy + (px/res - .5)*scale."""
import bpy, sys, json
from mathutils import Vector
src, out = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
for o in list(bpy.data.objects):
    if o.name.startswith("Icosphere"): bpy.data.objects.remove(o)
arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]; arm.data.pose_position = "REST"
bpy.context.view_layer.update()
hb = arm.data.bones["mixamorig:Head"]; hh = arm.matrix_world @ hb.head_local; ht = arm.matrix_world @ hb.tail_local
ms = [o for o in bpy.data.objects if o.type == "MESH"]
zmax = max((o.matrix_world @ Vector(c)).z for o in ms for c in o.bound_box)
cz = (hh.z + zmax) / 2; scale = (zmax - hh.z) * 1.5; cx = 0.0; cy = hh.y
sc = bpy.context.scene; res = 1000
sc.render.engine = "BLENDER_EEVEE_NEXT"; sc.render.resolution_x = sc.render.resolution_y = res
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
cd = bpy.data.cameras.new("c"); cd.type = "ORTHO"; cd.ortho_scale = scale
cam = bpy.data.objects.new("c", cd); sc.collection.objects.link(cam); sc.camera = cam
C = Vector((cx, cy, cz))
for nm, loc in (("front", (cx, cy - 2, cz)), ("right", (2, cy, cz))):
    cam.location = loc; cam.rotation_euler = (C - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{out}_{nm}.png"; bpy.ops.render.render(write_still=True)
print("FACE_MAP " + json.dumps({"cx": cx, "cy": cy, "cz": cz, "scale": scale, "res": res, "head": list(hh), "zmax": zmax}))
