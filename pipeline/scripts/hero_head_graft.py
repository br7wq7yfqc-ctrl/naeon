"""Graft a regenerated Tripo head bust onto an already rigged + animated Tripo body (raw <hero>_anim.glb space).
Blender -b --python hero_head_graft.py -- <anim.glb> <head.glb> <out.glb> <preview_dir> [json overrides]
 1. cut height: lowest z above which the head column has (almost) no metallic (armor) texels, for body and bust
 2. align bust to the old head: orientation candidates (0/180 deg yaw), scale init from top-region extents, ICP (Umeyama
    similarity, trimmed) on the upper old head
 3. bisect both at z_cut, delete old head / bust below, bridge the two neck loops
 4. atlas: body UVs x0.8 (textures resized into the 0.8 corner), head re-unwrapped into the u>0.8 strip and baked there
    (Color/ORM as emission from the bust's own maps, NormalGL as tangent-space shading normal) -> one 4096 material
 5. skin weights copied from the original body (nearest face interpolated) -> head follows Head/Neck; actions untouched
Writes <out.glb> (PNG textures) and preview renders; prints GRAFT_INFO json."""
import bpy, bmesh, sys, json, math, os
import numpy as np
from mathutils import Vector, Matrix, kdtree

argv = sys.argv[sys.argv.index("--") + 1:]
anim_p, head_p, out_p, prev_dir = argv[:4]
cfg = json.loads(argv[4]) if len(argv) > 4 else {}
os.makedirs(prev_dir, exist_ok=True)
info = {}
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=anim_p)
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
body = next(o for o in bpy.data.objects if o.type == "MESH" and o.find_armature() == arm)
arm.data.pose_position = "REST"; bpy.context.view_layer.update()
pre = set(bpy.data.objects); pre_img = set(bpy.data.images); pre_mat = set(bpy.data.materials)
bpy.ops.import_scene.gltf(filepath=head_p)
head = next(o for o in bpy.data.objects if o not in pre and o.type == "MESH")
for o in [o for o in bpy.data.objects if o not in pre and o != head]: bpy.data.objects.remove(o, do_unlink=True)
hmat = head.material_slots[0].material; bmat = body.material_slots[0].material

def imgs_of(mat):
    d = {}
    for n in mat.node_tree.nodes:
        if n.type == "TEX_IMAGE" and n.image:
            k = n.image.name.split("_")[0].lower(); d[k] = n
    return d   # color / orm / normalgl
BI = imgs_of(bmat); HI = imgs_of(hmat)

def apply_mw(o):
    o.data.transform(o.matrix_world); o.matrix_world = Matrix()
apply_mw(head)
if body.parent is None: pass

def verts_w(o):
    n = len(o.data.vertices); a = np.empty(n * 3); o.data.vertices.foreach_get("co", a); a = a.reshape(n, 3)
    M = np.array(o.matrix_world); return a @ M[:3, :3].T + M[:3, 3]

def vert_metal(o, img):
    """per-vertex metalness sampled from ORM (B) at the vertex's first loop UV"""
    W, H = img.size; px = np.array(img.pixels[:], np.float32).reshape(H, W, 4)
    me = o.data; uv = np.empty(len(me.loops) * 2); me.uv_layers.active.data.foreach_get("uv", uv); uv = uv.reshape(-1, 2)
    lv = np.empty(len(me.loops), np.int64); me.loops.foreach_get("vertex_index", lv)
    vuv = np.zeros((len(me.vertices), 2)); vuv[lv] = uv
    x = (vuv[:, 0] % 1 * W).astype(int).clip(0, W - 1); y = (vuv[:, 1] % 1 * H).astype(int).clip(0, H - 1)
    return px[y, x, 2]

def cut_height(P, metal, cx, cy, r, z_lo, z_hi):
    """lowest z (scan down from z_hi) such that above it, inside the head column, metal verts < 1%"""
    col = (np.hypot(P[:, 0] - cx, P[:, 1] - cy) < r)
    zs = np.linspace(z_hi, z_lo, 200); best = z_hi
    for z in zs:
        m = col & (P[:, 2] > z)
        if m.sum() < 50: continue
        if (metal[m] > 0.5).mean() < 0.01: best = z
        else: break
    return best

bones = {b.name.split(":")[-1]: arm.matrix_world @ b.head_local for b in arm.data.bones}
P = verts_w(body); top = P[:, 2].max()
hb = bones["Head"]; nk = bones["Neck"]
cx, cy = float(hb.x), float(hb.y)
r_col = cfg.get("col_r", 0.11 * top)
bm_metal = vert_metal(body, BI["orm"].image)
z_cut_b = cut_height(P, bm_metal, cx, cy, r_col, nk.z - 0.06 * top, top - 0.05 * top)
info["z_cut_body"] = round(z_cut_b, 4)

# ---------- align ----------
oldm = (P[:, 2] > z_cut_b) & (np.hypot(P[:, 0] - cx, P[:, 1] - cy) < r_col * 1.6)
OH = P[oldm]; Hh = top - z_cut_b
up = OH[OH[:, 2] > z_cut_b + cfg.get("icp_from", 0.25) * Hh]
rng = np.random.default_rng(0)
if len(up) > 5000: up = up[rng.choice(len(up), 5000, replace=False)]
Q0 = verts_w(head)

def ext(X, z0):
    m = X[X[:, 2] > z0]; return m.max(0) - m.min(0), (m.max(0) + m.min(0)) / 2

def umeyama(A, B):   # find s,R,t: s R A + t ~ B
    ma, mb = A.mean(0), B.mean(0); A0, B0 = A - ma, B - mb
    U, S, Vt = np.linalg.svd(B0.T @ A0 / len(A)); D = np.eye(3)
    if np.linalg.det(U @ Vt) < 0: D[2, 2] = -1
    R = U @ D @ Vt; s = np.trace(np.diag(S) @ D) / (A0 ** 2).sum(1).mean()
    return s, R, mb - s * R @ ma

best = None
for yaw in cfg.get("yaws", [0.0, 180.0]):
    c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    R0 = np.array([[c, -sn, 0], [sn, c, 0], [0, 0, 1]]); Q = Q0 @ R0.T
    s = 1.0; t = np.zeros(3)
    eo, co = ext(OH, top - 0.45 * Hh)
    for _ in range(6):
        qt = Q[:, 2].max(); en, cn = ext(Q, qt - 0.45 * Hh / s)
        s = float(np.median([eo[0] / en[0], eo[1] / en[1]]))
    Qs = Q * s; qt = Qs[:, 2].max(); en, cn = ext(Qs, qt - 0.45 * Hh)
    t = np.array([co[0] - cn[0], co[1] - cn[1], top - qt]); Qs = Qs + t
    T = np.eye(4); T[:3, :3] = s * R0; T[:3, 3] = t
    for it in range(40):
        kd = kdtree.KDTree(len(Qs))
        for i, q in enumerate(Qs): kd.insert(q, i)
        kd.balance()
        nn = [kd.find(p) for p in up]; idx = np.array([n[1] for n in nn]); d = np.array([n[2] for n in nn])
        keep = d < max(np.median(d) * 2.5, 1e-4)
        s2, R2, t2 = umeyama(Qs[idx[keep]], up[keep])
        Qs = (s2 * (R2 @ Qs.T)).T + t2
        T2 = np.eye(4); T2[:3, :3] = s2 * R2; T2[:3, 3] = t2; T = T2 @ T
    err = float(np.median(d))
    info.setdefault("icp", {})[str(yaw)] = round(err, 5)
    if best is None or err < best[0]: best = (err, T, yaw)
def snout_dir(X, z0, z1):
    B = X[(X[:, 2] > z0) & (X[:, 2] < z1)]; c = B[:, :2].mean(0); d = B[:, :2] - c; r = np.hypot(d[:, 0], d[:, 1])
    far = d[r >= np.percentile(r, 98)]; v = far.mean(0); return v / (np.linalg.norm(v) + 1e-9)
sd_old = snout_dir(OH, z_cut_b + 0.25 * Hh, z_cut_b + 0.6 * Hh)
info["snout_old"] = [round(float(x), 2) for x in sd_old]
cands = []
for yaw in cfg.get("yaws", [0.0, 180.0]):
    pass
err, T, yaw = best
Qt = (T[:3, :3] @ Q0.T).T + T[:3, 3]
sd_new = snout_dir(Qt[np.hypot(Qt[:, 0] - cx, Qt[:, 1] - cy) < r_col * 1.6], z_cut_b + 0.25 * Hh, z_cut_b + 0.6 * Hh)
info["snout_new"] = [round(float(x), 2) for x in sd_new]; info["snout_dot"] = round(float(sd_old @ sd_new), 2)
info["yaw"] = yaw; info["icp_err"] = round(err, 5); info["scale"] = round(float(np.cbrt(np.linalg.det(T[:3, :3]))), 4)
head.data.transform(Matrix(T.tolist()))
Qh = verts_w(head)
hm_metal = vert_metal(head, HI["orm"].image)
z_cut_h = cut_height(Qh, hm_metal, cx, cy, r_col, nk.z - 0.06 * top, top - 0.05 * top)
# metal-profile cut is unreliable on Tripo busts (metal noise in the fur) -> default: just below the Neck bone head
z_cut = cfg["z_cut"] if "z_cut" in cfg else (max(z_cut_b, z_cut_h) + cfg.get("cut_margin", 0.004 * top) if cfg.get("metal_cut") else nk.z - cfg.get("neck_off", 0.0112) * top)
def prof(X, met):
    col = np.hypot(X[:, 0] - cx, X[:, 1] - cy) < r_col; out = []
    for z in np.arange(nk.z - 0.08 * top, top, 0.01 * top):
        m = col & (np.abs(X[:, 2] - z) < 0.005 * top)
        if m.sum() > 5: out.append((round(float(z), 3), int(m.sum()), round(float((met[m] > 0.5).mean()), 2), round(float(np.hypot(X[m, 0] - cx, X[m, 1] - cy).mean()), 3)))
    return out
info["prof_body"] = prof(P, bm_metal); info["prof_head"] = prof(Qh, hm_metal)
info["z_cut_head"] = round(z_cut_h, 4); info["z_cut"] = round(z_cut, 4)

# ---------- weights: keep a copy of the original body as transfer source ----------
src = body.copy(); src.data = body.data.copy(); bpy.context.scene.collection.objects.link(src)

Mb = body.matrix_world.copy(); Mbi = Mb.inverted()
head.data.transform(Mbi)            # head now lives in the body's local space (join keeps coordinates)
head.matrix_world = Mb
PCO = Mbi @ Vector((0, 0, 0)); PNO = (Mbi.to_3x3() @ Vector((0, 0, 1))).normalized()
def lz(co): return (co - PCO).dot(PNO)   # signed height above the cut plane, local units
def bisect(o, z, keep_above, col_only=False):
    bm = bmesh.new(); bm.from_mesh(o.data)
    geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
    pco = Mbi @ Vector((0, 0, z))
    bmesh.ops.bisect_plane(bm, geom=geom, plane_co=pco, plane_no=PNO, clear_inner=keep_above, clear_outer=False)
    if not keep_above:
        def wc(f): return Mb @ f.calc_center_median()
        kill = [f for f in bm.faces if wc(f).z > z + 1e-6 and (not col_only or math.hypot(wc(f).x - cx, wc(f).y - cy) < r_col * 2.2)]
        bmesh.ops.delete(bm, geom=kill, context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(o.data); bm.free(); o.data.update()
# blend the bust's neck onto the old neck surface over a band above the cut (no step at the seam)
from mathutils.bvhtree import BVHTree
sv = [v.co.copy() for v in src.data.vertices]; sp = [tuple(p.vertices) for p in src.data.polygons]
bvh = BVHTree.FromPolygons(sv, sp)
band = cfg.get("blend_band", 0.035 * top); nblend = 0
for v in head.data.vertices:
    wz = (Mb @ v.co).z - z_cut
    if wz < band:
        w = 1.0 if wz <= 0 else 1.0 - wz / band; w = w * w * (3 - 2 * w)
        hit = bvh.find_nearest(v.co)
        if hit[0] is not None: v.co = v.co.lerp(hit[0], w); nblend += 1
head.data.update(); info["blend_verts"] = nblend
bisect(head, z_cut, True)
bisect(body, z_cut, False, col_only=True)

# ---------- head UV -> strip, bake ----------
for o in bpy.context.scene.objects: o.select_set(False)
bpy.context.view_layer.objects.active = head; head.select_set(True)
orig_uv = head.data.uv_layers.active.name
nuv = head.data.uv_layers.new(name="graft"); head.data.uv_layers.active = nuv
if cfg.get("smart_uv"):   # default: keep Tripo's own (large) charts of the bust, only repacked into the strip
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.003)
    bpy.ops.object.mode_set(mode="OBJECT")
U = cfg.get("strip", 0.8)
uv = np.empty(len(head.data.loops) * 2); head.data.uv_layers["graft"].data.foreach_get("uv", uv); uv = uv.reshape(-1, 2)
uv[:, 0] = U + (1 - U) * uv[:, 0]; head.data.uv_layers["graft"].data.foreach_set("uv", uv.ravel())
bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.select_all(action="SELECT")
try: bpy.ops.uv.pack_islands(udim_source="ORIGINAL_AABB", rotate=True, margin=0.004)
except TypeError: bpy.ops.uv.pack_islands(rotate=True, margin=0.002)
bpy.ops.object.mode_set(mode="OBJECT")
uv = np.empty(len(head.data.loops) * 2); head.data.uv_layers["graft"].data.foreach_get("uv", uv); uv = uv.reshape(-1, 2)
info["strip_uv_range"] = [round(float(uv[:, 0].min()), 3), round(float(uv[:, 0].max()), 3), round(float(uv[:, 1].min()), 3), round(float(uv[:, 1].max()), 3)]
for l in head.data.uv_layers: l.active_render = (l.name == "graft")

nt = hmat.node_tree; N = 4096
uvn = nt.nodes.new("ShaderNodeUVMap"); uvn.uv_map = orig_uv
for k in ("color", "orm", "normalgl"):
    nt.links.new(uvn.outputs["UV"], HI[k].inputs["Vector"])
for n in nt.nodes:
    if n.type == "NORMAL_MAP": n.uv_map = orig_uv
sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.samples = 1; sc.cycles.device = "CPU"
sc.render.bake.margin = 16; sc.render.bake.use_clear = True
out_node = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"); bsdf_link = out_node.inputs["Surface"].links[0].from_socket
emit = nt.nodes.new("ShaderNodeEmission")
baked = {}
for k, btype in (("color", "EMIT"), ("orm", "EMIT"), ("normalgl", "NORMAL")):
    img = bpy.data.images.new(f"bake_{k}", N, N, alpha=False, float_buffer=False)
    if k != "color": img.colorspace_settings.name = "Non-Color"
    tn = nt.nodes.new("ShaderNodeTexImage"); tn.image = img
    for n in nt.nodes: n.select = False
    tn.select = True; nt.nodes.active = tn
    if btype == "EMIT":
        nt.links.new(HI[k].outputs["Color"], emit.inputs["Color"]); nt.links.new(emit.outputs["Emission"], out_node.inputs["Surface"])
        bpy.ops.object.bake(type="EMIT")
    else:
        nt.links.new(bsdf_link, out_node.inputs["Surface"])
        bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT")
    baked[k] = np.array(img.pixels[:], np.float32).reshape(N, N, 4)
    if k == "color": cover = baked[k][..., :3].max(2) > 0.004   # texels the bake wrote (+margin)
    nt.nodes.remove(tn)
nt.links.new(bsdf_link, out_node.inputs["Surface"])
# push-pull fill of the empty strip texels (no black bleeding at chart borders / mip levels)
def fill_empty(A, M, it=48):
    A = A.copy(); M = M.copy()
    for _ in range(it):
        if M.all(): break
        acc = np.zeros_like(A); cnt = np.zeros(M.shape, np.float32)
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            Ms = np.roll(M, (dy, dx), (0, 1)); As = np.roll(A, (dy, dx), (0, 1))
            acc += As * Ms[..., None]; cnt += Ms
        new = (~M) & (cnt > 0); A[new] = acc[new] / cnt[new][:, None]; M |= new
    return A
B0 = int(round(N * cfg.get("strip", 0.8)))
for k in baked:
    baked[k][:, B0:, :3] = fill_empty(baked[k][:, B0:, :3], cover[:, B0:])
# head keeps only the strip UV, renamed to the body's UV name
uv = np.empty(len(head.data.loops) * 2); head.data.uv_layers["graft"].data.foreach_get("uv", uv)
head.data.uv_layers.remove(head.data.uv_layers[orig_uv]); head.data.uv_layers["graft"].name = body.data.uv_layers.active.name

# ---------- body UV x U, combined atlas ----------
bl = body.data.uv_layers.active
buv = np.empty(len(body.data.loops) * 2); bl.data.foreach_get("uv", buv); bl.data.foreach_set("uv", buv * U)
B = int(round(N * U))
for k in ("color", "orm", "normalgl"):
    im = BI[k].image; c = im.copy(); c.scale(B, B)
    a = np.array(c.pixels[:], np.float32).reshape(B, B, 4)
    out = np.zeros((N, N, 4), np.float32); out[..., 3] = 1
    if k == "normalgl": out[..., :3] = (0.5, 0.5, 1.0)
    elif k == "orm": out[..., :3] = (1.0, 0.8, 0.0)
    out[:B, :B] = a; out[:, B:] = baked[k][:, B:]; out[:, B:, 3] = 1
    im.scale(N, N); im.pixels[:] = out.ravel(); im.pack()
    bpy.data.images.remove(c)

# ---------- weights ----------
for vg in body.vertex_groups: head.vertex_groups.new(name=vg.name)
dt = head.modifiers.new("dt", "DATA_TRANSFER"); dt.object = src; dt.use_vert_data = True
dt.data_types_verts = {"VGROUP_WEIGHTS"}; dt.vert_mapping = "POLYINTERP_NEAREST"
dt.layers_vgroup_select_src = "ALL"; dt.layers_vgroup_select_dst = "NAME"
bpy.context.view_layer.objects.active = head; bpy.ops.object.modifier_apply(modifier="dt")
bpy.data.objects.remove(src, do_unlink=True)

# ---------- join + bridge ----------
head.data.materials.clear(); head.data.materials.append(bmat)
for o in bpy.context.scene.objects: o.select_set(False)
body.select_set(True); head.select_set(True); bpy.context.view_layer.objects.active = body
body_nv = len(body.data.vertices)
bpy.ops.object.join()
bm = bmesh.new(); bm.from_mesh(body.data); bm.verts.ensure_lookup_table()
bnd = [e for e in bm.edges if e.is_boundary and all(abs((Mb @ v.co).z - z_cut) < 2e-4 for v in e.verts)]
def loops_of(edges):
    es = set(edges); out = []
    while es:
        e = es.pop(); comp = {e}; stack = [e]
        while stack:
            x = stack.pop()
            for v in x.verts:
                for y in v.link_edges:
                    if y in es: es.discard(y); comp.add(y); stack.append(y)
        out.append(list(comp))
    return sorted(out, key=len, reverse=True)
seam = list({v for e in bnd for v in e.verts})
rd = bmesh.ops.remove_doubles(bm, verts=seam, dist=cfg.get("weld", 0.0025))
bm.verts.ensure_lookup_table(); bm.edges.ensure_lookup_table()
bnd = [e for e in bm.edges if e.is_valid and e.is_boundary and all(abs((Mb @ v.co).z - z_cut) < 2e-4 for v in e.verts)]
info["seam_open_edges_after_weld"] = len(bnd)
lb = loops_of([e for e in bnd if e.verts[0].index < body_nv]); lh = loops_of([e for e in bnd if e.verts[0].index >= body_nv])
info["cut_loops_body"] = [len(l) for l in lb[:5]]; info["cut_loops_head"] = [len(l) for l in lh[:5]]
bridged = 0
if lb and lh:
    # snap head boundary ring onto the body ring radius around the neck axis (removes the step), then bridge
    def ring_r(lp):
        vs = {v for e in lp for v in e.verts}; c = sum((v.co for v in vs), Vector()) / len(vs); return vs, c
    vb, cb = ring_r(lb[0]); vh, ch = ring_r(lh[0])
    kdb = kdtree.KDTree(len(vb)); vbl = list(vb)
    for i, v in enumerate(vbl): kdb.insert(v.co, i)
    kdb.balance()
    res = bmesh.ops.bridge_loops(bm, edges=lb[0] + lh[0])
    bridged = len(res.get("faces", []))
    uvl = bm.loops.layers.uv.active
    hv_uv = {}
    for v in vh:
        for l in v.link_loops:
            if l.face not in res["faces"]: hv_uv[v.index] = l[uvl].uv.copy(); break
    kdh = kdtree.KDTree(len(vh)); vhl = list(vh)
    for i, v in enumerate(vhl): kdh.insert(v.co, i)
    kdh.balance()
    for f in res["faces"]:
        for l in f.loops:
            v = l.vert; hv = v if v.index in hv_uv else vhl[kdh.find(v.co)[1]]
            if hv.index in hv_uv: l[uvl].uv = hv_uv[hv.index]
    # bridge verts are shared: weights already present on both rings
info["bridge_faces"] = bridged
bm.to_mesh(body.data); bm.free(); body.data.update()
for p in body.data.polygons: p.material_index = 0
while len(body.data.materials) > 1: body.data.materials.pop(index=1)
for p in body.data.polygons: p.use_smooth = True
info["verts"] = len(body.data.vertices); info["tris"] = sum(len(p.vertices) - 2 for p in body.data.polygons)

# ---------- cleanup + export ----------
for m in list(bpy.data.materials):
    if m != bmat and m.users == 0: bpy.data.materials.remove(m)
for i in list(bpy.data.images):
    if i.users == 0: bpy.data.images.remove(i)
sc.render.engine = "BLENDER_EEVEE_NEXT"
arm.data.pose_position = "POSE"
for a in bpy.data.actions: a.use_fake_user = True
for o in bpy.context.scene.objects: o.select_set(o in (arm, body))
bpy.context.view_layer.objects.active = arm
bpy.ops.export_scene.gltf(filepath=out_p, export_format="GLB", use_selection=True, export_yup=True, export_apply=False,
                          export_skins=True, export_animations=True, export_animation_mode="ACTIONS",
                          export_image_format="AUTO", export_force_sampling=True)
# ---------- previews (rest pose; hero faces +X in raw space) ----------
arm.data.pose_position = "REST"; bpy.context.view_layer.update()
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 1.0
ld = bpy.data.lights.new("l", "SUN"); ld.energy = 3; L = bpy.data.objects.new("l", ld); sc.collection.objects.link(L); L.rotation_euler = (0.9, 0.2, 1.2)
cd = bpy.data.cameras.new("c"); cd.lens = 85; cam = bpy.data.objects.new("c", cd); sc.collection.objects.link(cam); sc.camera = cam
sc.render.resolution_x = 900; sc.render.resolution_y = 900
hc = Vector((cx + 0.03 * top, cy, top - 0.09 * top)); D = 0.42 * top
for nm, d in (("front", Vector((1, 0, 0.1))), ("34", Vector((0.75, 0.65, 0.1))), ("side", Vector((0, 1, 0.05))), ("back", Vector((-1, 0.2, 0.1))), ("neck", Vector((0.6, -0.6, -0.25)))):
    cam.location = hc + d.normalized() * D; cam.rotation_euler = (hc - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = os.path.join(prev_dir, f"graft_{nm}.png"); bpy.ops.render.render(write_still=True)
print("GRAFT_INFO", json.dumps(info))
