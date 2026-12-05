"""Quick Eevee preview of a raw Tripo GLB (no processing): front / 3/4 / side / back / face.
Usage: Blender -b --python hero_gen_preview.py -- <in.glb> <out_prefix>"""
import bpy, sys, math
from mathutils import Vector
src, pre = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
ms = [o for o in sc.objects if o.type == "MESH"]
pts = [o.matrix_world @ Vector(c) for o in ms for c in o.bound_box]
lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
ctr = (lo + hi) / 2; h = hi.z - lo.z
sc.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE"
sc.render.resolution_x, sc.render.resolution_y = 900, 1200
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.35, 0.35, 0.37, 1)
for rot, en in (((50, 0, 30), 3.0), ((60, 0, -140), 1.5)):
    l = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); l.data.energy = en
    l.rotation_euler = [math.radians(x) for x in rot]; sc.collection.objects.link(l)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
def shot(name, loc, tgt, lens=50):
    cam.data.lens = lens; cam.location = loc
    cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{pre}_{name}.png"; bpy.ops.render.render(write_still=True)
d = h * 2.4
# Tripo faces -Y? detect by trying front along -Y (Blender import of glTF +Z forward -> -Y)
shot("front", (ctr.x, ctr.y - d, ctr.z), ctr); shot("34", (ctr.x + d * 0.6, ctr.y - d * 0.8, ctr.z), ctr)
shot("side", (ctr.x + d, ctr.y, ctr.z), ctr); shot("back", (ctr.x, ctr.y + d, ctr.z), ctr)
fc = Vector((ctr.x, ctr.y, lo.z + h * 0.9))
shot("face", (ctr.x + h * 0.1, ctr.y - h * 0.7, fc.z), fc, lens=85)
print("PREVIEW_DONE", round(h, 3))
