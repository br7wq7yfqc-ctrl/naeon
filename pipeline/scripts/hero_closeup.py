"""Textured Eevee close-ups of a processed hero GLB (rest pose, hero faces -Y).
Blender -b --python hero_closeup.py -- <lod0.glb> <out_prefix> <name:cx,cy,cz:tx,ty,tz[:lens]> ...   (sun + env light, 900x720)"""
import bpy, sys
from mathutils import Vector
import os
a = sys.argv[sys.argv.index("--") + 1:]; glb, pre, views = a[0], a[1], a[2:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=glb)
for o in list(bpy.data.objects):
    if o.name.startswith("Icosphere"): bpy.data.objects.remove(o)
import os
for o in bpy.data.objects:
    if o.type == "ARMATURE":
        act = os.environ.get("HERO_ACTION")
        if act and bpy.data.actions.get(act):
            o.data.pose_position = "POSE"
            if o.animation_data is None: o.animation_data_create()
            o.animation_data.action = bpy.data.actions[act]
            bpy.context.scene.frame_set(int(os.environ.get("HERO_FRAME", "12")))
        else:
            o.data.pose_position = "REST"
if os.environ.get("HERO_DEBUG") == "nonormal":   # geometry only: drop the normal map
    for m in bpy.data.materials:
        if m.use_nodes:
            for n in m.node_tree.nodes:
                if n.type == "BSDF_PRINCIPLED":
                    for l in list(n.inputs["Normal"].links): m.node_tree.links.remove(l)
dbg = os.environ.get("HERO_DEBUG")   # "metal" | "rough": show the ORM channel as emission on the Tripo material
if dbg in ("metal", "rough"):
    for m in bpy.data.materials:
        if m.use_nodes and m.name.startswith("tripo_material"):
            nt = m.node_tree; pb = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"); sep = next(n for n in nt.nodes if n.type == "SEPARATE_COLOR")
            ch = sep.outputs["Blue" if dbg == "metal" else "Green"]
            comb = nt.nodes.new("ShaderNodeCombineColor"); [nt.links.new(ch, comb.inputs[i]) for i in range(3)]
            for l in list(pb.inputs["Base Color"].links): nt.links.remove(l)
            pb.inputs["Base Color"].default_value = (0, 0, 0, 1); nt.links.new(comb.outputs[0], pb.inputs["Emission Color"]); pb.inputs["Emission Strength"].default_value = 1.0
sc = bpy.context.scene
for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
    try: sc.render.engine = eng; break
    except Exception: pass
sc.render.resolution_x, sc.render.resolution_y = 900, 720
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 0.9
ld = bpy.data.lights.new("l", "SUN"); ld.energy = 3.2; L = bpy.data.objects.new("l", ld); sc.collection.objects.link(L); import os; L.rotation_euler = tuple(float(x) for x in os.environ.get("HERO_SUN", "0.9,0.15,-0.5").split(","))
cd = bpy.data.cameras.new("c"); cam = bpy.data.objects.new("c", cd); sc.collection.objects.link(cam); sc.camera = cam
for v in views:
    p = v.split(":"); nm = p[0]; c = [float(x) for x in p[1].split(",")]; t = [float(x) for x in p[2].split(",")]
    cd.lens = float(p[3]) if len(p) > 3 else 85
    cam.location = Vector(c); cam.rotation_euler = (Vector(t) - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = f"{pre}_{nm}.png"; bpy.ops.render.render(write_still=True)
