"""Texture/material probe of a processed hero GLB. Blender -b --python hero_probe.py -- <glb> [zmin zmax]"""
import bpy, sys, numpy as np
sys.path.insert(0, __file__.rsplit("/", 1)[0]); import hero_decal as hd
a = sys.argv[sys.argv.index("--") + 1:]; glb = a[0]; z0, z1 = (float(a[1]), float(a[2])) if len(a) > 2 else (1.52, 1.80)
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=glb)
for o in bpy.data.objects:
    if o.type == "ARMATURE": o.data.pose_position = "REST"
bpy.context.view_layer.update()
for m in bpy.data.materials:
    if not m.use_nodes: continue
    print("MAT", m.name, [(n.type, n.label or n.name) for n in m.node_tree.nodes if n.type != "TEX_IMAGE"][:8])
    for n in m.node_tree.nodes:
        if n.type == "BSDF_PRINCIPLED":
            print("  princ", {k: (round(n.inputs[k].default_value, 3) if hasattr(n.inputs[k].default_value, '__float__') else None) for k in ("Metallic", "Roughness", "Specular IOR Level", "Coat Weight", "Sheen Weight") if k in n.inputs}, [(l.from_node.label or l.from_node.name, l.to_socket.name) for l in n.inputs["Base Color"].links + n.inputs["Roughness"].links + n.inputs["Metallic"].links + n.inputs["Normal"].links])
print("IMGS", [(i.name, i.size[0], i.size[1], i.colorspace_settings.name) for i in bpy.data.images])
obj = next(o for o in bpy.data.objects if o.type == "MESH" and len(o.data.polygons) > 5000)
me = obj.data; uvl = me.uv_layers.active.data; mw = obj.matrix_world
print("MESH", obj.name, len(me.polygons), "slots", [s.material.name for s in obj.material_slots])
img = lambda pre: next((i for i in bpy.data.images if i.name.lower().startswith(pre)), None)
imC, imO = img("color"), img("orm")
for nm, im in (("C", imC), ("O", imO)):
    print(nm, im.name if im else None, im.size[:] if im else None)
W, H = imC.size; C = np.array(imC.pixels[:], np.float32).reshape(H, W, 4)
Wo, Ho = imO.size; O = np.array(imO.pixels[:], np.float32).reshape(Ho, Wo, 4)
def stats(name, sel):
    px = []; po = []; nf = 0
    for p in me.polygons:
        c = np.array(mw @ p.center)
        if not sel(c): continue
        r = hd._face_px(p, uvl, W, H)
        if r is None: continue
        px.append(C[r[0] % H, r[1] % W, :3]); ro = hd._face_px(p, uvl, Wo, Ho); po.append(O[ro[0] % Ho, ro[1] % Wo, :3]); nf += 1
    px = np.concatenate(px); po = np.concatenate(po); lum = px @ np.array([.2126, .7152, .0722])
    q = lambda v: [round(float(x), 3) for x in np.percentile(v, [5, 50, 95])]
    print("REG", name, "faces", nf, "rgb_mean", [round(float(x), 3) for x in px.mean(0)], "lum", q(lum), "rough", q(po[:, 1]), "metal", q(po[:, 2]), "ao", q(po[:, 0]))
stats("nape y>0.03", lambda c: z0 < c[2] < z1 and c[1] > 0.03 and abs(c[0]) < 0.25)
stats("head front y<-0.05", lambda c: 1.62 < c[2] < z1 and c[1] < -0.05 and abs(c[0]) < 0.25)
stats("neck/nape low z1.52-1.62 y>0", lambda c: 1.52 < c[2] < 1.62 and c[1] > 0.0 and abs(c[0]) < 0.2)
for zz in np.arange(1.50, 1.78, 0.04):
    stats(f"back z{zz:.2f}", lambda c, zz=zz: zz <= c[2] < zz + 0.04 and c[1] > 0.02 and abs(c[0]) < 0.25)
# dark/light fur albedo tint on the nape (head z>1.6, back)
def tint(name, sel):
    px = []
    for p in me.polygons:
        c = np.array(mw @ p.center)
        if not sel(c): continue
        r = hd._face_px(p, uvl, W, H)
        if r is not None: px.append(C[r[0] % H, r[1] % W, :3])
    px = np.concatenate(px); lum = px @ np.array([.2126, .7152, .0722])
    for lo, hi in ((0, .08), (.08, .2), (.2, .4), (.4, 1)):
        m = (lum >= lo) & (lum < hi)
        if m.sum(): print("TINT", name, lo, hi, int(m.sum()), [round(float(x), 3) for x in px[m].mean(0)])
tint("nape", lambda c: 1.6 < c[2] < 1.8 and c[1] > 0.03 and abs(c[0]) < 0.25)
tint("front", lambda c: 1.62 < c[2] < 1.8 and c[1] < -0.05 and abs(c[0]) < 0.25)
