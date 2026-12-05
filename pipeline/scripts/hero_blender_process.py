"""NAEON hero GLB processing (Blender 4.5 headless).
Usage: Blender -b --python hero_blender_process.py -- <in.glb> <name> <height_m> <out_dir> <render_dir>
Produces <out_dir>/<name>_lod0.glb (~40k tris), <name>_lod1.glb (~10k tris), textures <=2048,
origin at feet centre, scaled to canon height, Y-up on export; plus an Eevee preview render.
"""
import bpy, bmesh, sys, os, math, json
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
src, name, height, out_dir, render_dir = argv[0], argv[1], float(argv[2]), argv[3], argv[4]
LOD0, LOD1, TEX_MAX, MIN_ISLAND = 40000, 10000, 2048, 150
FACE_ROT_DEG = float(argv[5]) if len(argv) > 5 else -90.0

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
for o in bpy.context.scene.objects:
    o.select_set(False)
for o in meshes:
    o.select_set(True)
bpy.context.view_layer.objects.active = meshes[0]
if len(meshes) > 1:
    bpy.ops.object.join()
obj = bpy.context.view_layer.objects.active
# bake world transform into mesh data, drop parents/empties
from mathutils import Matrix
mw = obj.matrix_world.copy()
obj.parent = None
obj.data.transform(mw)
obj.matrix_world = Matrix.Identity(4)
# Tripo output faces +X in Blender; turn to face -Y (= +Z forward in glTF/Godot)
obj.data.transform(Matrix.Rotation(math.radians(FACE_ROT_DEG), 4, "Z"))
for o in list(bpy.context.scene.objects):
    if o != obj:
        bpy.data.objects.remove(o, do_unlink=True)
obj.select_set(True)
bpy.context.view_layer.objects.active = obj

def tri_count(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)

# cleanup: merge doubles, delete loose geometry, drop tiny islands, recalc normals
bm = bmesh.new(); bm.from_mesh(obj.data)
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
loose_v = [v for v in bm.verts if not v.link_faces]
bmesh.ops.delete(bm, geom=loose_v, context="VERTS")
bm.verts.ensure_lookup_table()
seen, islands = set(), []
for v in bm.verts:
    if v.index in seen: continue
    stack, isl = [v], []
    seen.add(v.index)
    while stack:
        cur = stack.pop(); isl.append(cur)
        for e in cur.link_edges:
            w = e.other_vert(cur)
            if w.index not in seen:
                seen.add(w.index); stack.append(w)
    islands.append(isl)
tiny = [v for isl in islands if len(isl) < MIN_ISLAND for v in isl]
removed_islands = sum(1 for isl in islands if len(isl) < MIN_ISLAND)
if tiny and len(tiny) < len(bm.verts) * 0.05:
    bmesh.ops.delete(bm, geom=tiny, context="VERTS")
else:
    removed_islands = 0
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
# sanity: outward normals give positive signed volume; flip whole mesh if recalc turned it inside-out
c0 = sum((v.co for v in bm.verts), Vector()) / max(1, len(bm.verts))
vol = sum((f.calc_center_median() - c0).dot(f.normal) * f.calc_area() for f in bm.faces)
flipped = vol < 0
if flipped:
    bmesh.ops.reverse_faces(bm, faces=bm.faces)
bm.to_mesh(obj.data); bm.free()
obj.data.update()

# scale to canon height, origin at feet centre
def bbox(o):
    cs = [v.co for v in o.data.vertices]
    return Vector((min(c.x for c in cs), min(c.y for c in cs), min(c.z for c in cs))), Vector((max(c.x for c in cs), max(c.y for c in cs), max(c.z for c in cs)))
mn, mx = bbox(obj)
s = height / (mx.z - mn.z)
obj.data.transform(Matrix.Scale(s, 4))
obj.data.update()
mn, mx = bbox(obj)
off = Vector(((mn.x + mx.x) / 2, (mn.y + mx.y) / 2, mn.z))
obj.data.transform(__import__("mathutils").Matrix.Translation(-off))
obj.location = (0, 0, 0)
obj.data.update()
mn, mx = bbox(obj)

# force opaque materials (Tripo colour alpha makes Eevee/Godot see-through)
for m in bpy.data.materials:
    if not m.use_nodes: continue
    for n in m.node_tree.nodes:
        if n.type == "BSDF_PRINCIPLED":
            a = n.inputs["Alpha"]
            for l in list(a.links): m.node_tree.links.remove(l)
            a.default_value = 1.0
    try: m.blend_method = "OPAQUE"
    except Exception: pass

# textures <= TEX_MAX
for img in bpy.data.images:
    if img.size[0] > TEX_MAX or img.size[1] > TEX_MAX:
        f = TEX_MAX / max(img.size)
        img.scale(int(img.size[0] * f), int(img.size[1] * f))
        img.pack()

info = {"name": name, "height_m": height, "src_tris": tri_count(obj), "removed_islands": removed_islands, "flipped_normals": flipped,
        "dims_m": [round(mx.x - mn.x, 3), round(mx.y - mn.y, 3), round(mx.z - mn.z, 3)],
        "textures": {i.name: list(i.size) for i in bpy.data.images}}

def decimate_to(o, target):
    t = tri_count(o)
    if t <= target: return t
    m = o.modifiers.new("dec", "DECIMATE"); m.ratio = target / t
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier=m.name)
    return tri_count(o)

def export(path):
    bpy.ops.object.select_all(action="DESELECT"); obj.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=True, export_image_format="AUTO")

os.makedirs(out_dir, exist_ok=True); os.makedirs(render_dir, exist_ok=True)
info["lod0_tris"] = decimate_to(obj, LOD0)
export(os.path.join(out_dir, f"{name}_lod0.glb"))

# preview render of LOD0 (Eevee)
sc = bpy.context.scene
for eng in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE"):
    try: sc.render.engine = eng; break
    except TypeError: pass
sc.render.resolution_x, sc.render.resolution_y = 1024, 1280
sc.render.film_transparent = False
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True
w.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.06, 0.08, 1)
w.node_tree.nodes["Background"].inputs[1].default_value = 0.6
try: sc.view_settings.view_transform = "AgX"
except Exception: pass
h = height
cam_d = bpy.data.cameras.new("cam"); cam_d.lens = 70
cam = bpy.data.objects.new("cam", cam_d); sc.collection.objects.link(cam); sc.camera = cam
target = Vector((0, 0, h * 0.5))
cam.location = Vector((h * 0.9, -h * 2.4, h * 0.6))
cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
def light(n, loc, e, col=(1, 1, 1), size=1.5):
    L = bpy.data.lights.new(n, "AREA"); L.energy = e * h * h; L.color = col; L.size = size
    o = bpy.data.objects.new(n, L); sc.collection.objects.link(o); o.location = loc
    o.rotation_euler = (target - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
light("key", (h * 1.5, -h * 1.5, h * 1.5), 90)
light("fill", (-h * 1.6, -h * 1.0, h * 0.8), 25, (0.8, 0.9, 1.0))
light("rim", (0, h * 1.8, h * 1.4), 120, (0.4, 0.8, 1.0))
pl = bpy.data.meshes.new("floor"); fo = bpy.data.objects.new("floor", pl); sc.collection.objects.link(fo)
bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=h * 3); bm.to_mesh(pl); bm.free()
mat = bpy.data.materials.new("floorm"); mat.use_nodes = True
mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.08, 0.09, 0.1, 1)
mat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.35
pl.materials.append(mat)
sc.render.filepath = os.path.join(render_dir, f"{name}.png")
bpy.ops.render.render(write_still=True)
bpy.data.objects.remove(fo, do_unlink=True)

info["lod1_tris"] = decimate_to(obj, LOD1)
export(os.path.join(out_dir, f"{name}_lod1.glb"))
print("HERO_INFO " + json.dumps(info))
