"""Open eyelids + natural 3D eyes for Tripo heroes (Blender, used by hero_rigged_process.py).

cfg (JSON): "eyes": [[x, z], [x, z]] eye centres seen from the front (m; symmetrised about the head midline),
 "a"/"a_out": inner/outer half width, "b_up"/"b_low": upper/lower half height, "tilt_deg": outer corner up,
 "rim_dark": lid-rim colour, "eye_r_ratio": eyeball radius / mean half width, "gaze_m": convergence distance,
 "rim_percentile": how deep the ball sits (lids drape over the rest), "lid_falloff_m",
 "iris_deg"/"pupil_deg": iris/pupil angular radius, "iris_recess": iris flattening under the cornea (0..1),
 "cornea_bulge": cornea dome height (fraction of radius), "iris": [r,g,b] amber.
Pipeline per eye pair:
 1. head midline from the head cross-section; both eye frames are computed on the left and MIRRORED to the right
    (exact symmetry: same almond, same ball, same gaze);
 2. densify, cut an almond opening, snap the rim to the almond curve, extrude a dark socket onto the ball;
 3. eyeball = sphere (recessed fibrous iris, round pupil, dark limbus, little sclera, lid-contact AO baked on top)
    + separate clear cornea dome (Blender: glossy transmission; glTF: near-transparent; Godot viewer swaps in a
    premultiplied-alpha clear-coat material, see godot/scripts/tools/hero_eye_materials.gd);
    gaze converges on a point gaze_m in front of the face; lids drape over the ball where it would poke through;
 4. skin textures: black lid rims blended into fur, de-tinted surroundings, matte lids, wet line on the lower lid.
Returns (protect_vertex_set, report)."""
import bpy, bmesh, math
import numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
from mathutils import interpolate


# ---------------------------------------------------------------- textures / materials
def _eye_texture(name, iris, iris_deg, pupil_deg, u_of_theta, size=1024):
    """Polar texture of a UV sphere whose +Z pole is the pupil. u_of_theta: (theta0, sign) so that
    u = (sign * theta + theta0) / 2pi maps the local azimuth (atan2(y, x)) to U; used for the top AO."""
    img = bpy.data.images.new(name, size, size, alpha=False)
    c = (np.arange(size) + 0.5) / size
    U, V = np.meshgrid(c, c)
    phi = (1.0 - V) * 180.0                                   # degrees from the pupil pole
    th0, sg = u_of_theta
    theta = (U * 2 * np.pi - th0) * sg                        # local azimuth, 0 = +X, pi/2 = +Y (up)
    rng = np.random.default_rng(11)
    iris = np.array(iris, dtype=np.float32)
    # radial fibres: many thin streaks + a few broad ones, modulated along the radius (crypts)
    nf = 220
    f1 = np.interp((U * nf) % nf, np.arange(nf + 1), np.r_[rng.random(nf), 0])
    f2 = np.interp((U * 37) % 37, np.arange(38), np.r_[rng.random(37), 0])
    rad = np.clip((phi - pupil_deg) / (iris_deg - pupil_deg), 0, 1)
    wav = 0.5 + 0.5 * np.sin(rad * 22 + f2 * 6.0)
    fib = 0.70 + 0.30 * f1 * (0.6 + 0.4 * wav)
    inner = iris * np.array([1.25, 1.15, 0.9]); outer = iris * np.array([0.62, 0.45, 0.35])
    col = inner * (1 - rad[..., None] ** 0.8) + outer * rad[..., None] ** 0.8
    col = col * fib[..., None]
    coll = np.exp(-((rad - 0.22) / 0.06) ** 2)               # collarette: lighter ring near the pupil
    col = col * (1 + 0.25 * coll[..., None])
    limb = np.clip((rad - 0.80) / 0.20, 0, 1)                # dark limbal ring
    col = col * (1 - 0.75 * limb[..., None] ** 1.5)
    sclera = np.array([0.16, 0.11, 0.075])                   # wolves show little white: dark warm sclera
    col = np.where((phi > iris_deg)[..., None], sclera, col)
    pupil = np.clip((phi - pupil_deg) / 1.2, 0, 1)[..., None]
    col = col * pupil + np.array([0.004, 0.003, 0.003]) * (1 - pupil)
    # lid contact shadow: upper part of the ball near the rim is in the lid's shadow
    up = np.sin(np.radians(phi)) * np.sin(theta)
    ao = 1 - 0.55 * np.clip((up - 0.15) / 0.55, 0, 1) * np.clip((phi - 18) / 30, 0, 1)
    ao *= 1 - 0.35 * np.clip((phi - iris_deg + 6) / 10, 0, 1)
    col = np.clip(col * ao[..., None], 0, 1)
    px = np.concatenate([col, np.ones((size, size, 1))], axis=2).astype(np.float32)
    img.pixels[:] = px.ravel(); img.pack()
    return img


def _eye_material(name, img):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage"); tex.image = img
    nt.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.42          # iris/sclera tissue; the gloss comes from the cornea
    b.inputs["Metallic"].default_value = 0.0
    if "Specular IOR Level" in b.inputs: b.inputs["Specular IOR Level"].default_value = 0.3
    return m


def _cornea_material(name):
    """Clear cornea: fully transparent + additive sharp specular (Add(Transparent, Principled black)).
    finalize_for_export() re-wires the Principled straight to the output for glTF."""
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]; out = nt.nodes["Material Output"]
    b.inputs["Base Color"].default_value = (0, 0, 0, 1)
    b.inputs["Roughness"].default_value = 0.14
    b.inputs["IOR"].default_value = 1.376
    if "Specular IOR Level" in b.inputs: b.inputs["Specular IOR Level"].default_value = 0.5
    tr = nt.nodes.new("ShaderNodeBsdfTransparent"); add = nt.nodes.new("ShaderNodeAddShader")
    nt.links.new(tr.outputs[0], add.inputs[0]); nt.links.new(b.outputs[0], add.inputs[1])
    nt.links.new(add.outputs[0], out.inputs["Surface"])
    for attr, v in (("surface_render_method", "BLENDED"), ("blend_method", "BLEND"),
                    ("use_transparency_overlap", False), ("show_transparent_back", False)):
        try: setattr(m, attr, v)
        except Exception: pass
    return m


def finalize_for_export():
    """glTF/Godot: cornea = Principled (white, alpha 0.06, smooth) straight to the output;
    the Godot viewer swaps it for a premultiplied-alpha clear-coat material by name."""
    for m in bpy.data.materials:
        if m.name.startswith("eye_cornea"):
            nt = m.node_tree; b = nt.nodes["Principled BSDF"]
            nt.links.new(b.outputs[0], nt.nodes["Material Output"].inputs["Surface"])
            b.inputs["Base Color"].default_value = (1, 1, 1, 1)
            b.inputs["Alpha"].default_value = 0.06
            try: m.blend_method = "BLEND"
            except Exception: pass


# ---------------------------------------------------------------- helpers
def _mirror_obj(src, name, x0):
    """Exact mirror copy about the plane x = x0 (normals fixed)."""
    me = src.data.copy(); ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
    M = Matrix.Translation((x0, 0, 0)) @ Matrix.Diagonal((-1, 1, 1, 1)) @ Matrix.Translation((-x0, 0, 0))
    me.transform(src.matrix_world); me.transform(M); ob.matrix_world = Matrix.Identity(4)
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    return ob


def _u_of_theta(me):
    """Recover how U maps to the local azimuth on a UV sphere (theta0, sign)."""
    uv = me.uv_layers.active.data; samp = []
    for l in me.loops:
        co = me.vertices[l.vertex_index].co
        if abs(co.z) < 0.6 and 0.05 < uv[l.index].uv.x < 0.95:
            samp.append((math.atan2(co.y, co.x), uv[l.index].uv.x * 2 * math.pi))
        if len(samp) > 40: break
    best = None
    for sg in (1, -1):
        offs = [((u - sg * t) % (2 * math.pi)) for t, u in samp]
        o = offs[0]; err = sum(min(abs(x - o), 2 * math.pi - abs(x - o)) for x in offs)
        if best is None or err < best[0]: best = (err, o, sg)
    # u*2pi = sg*theta + o  ->  theta = (u*2pi - o) * sg
    return best[1], best[2]


def _raster(tex, uvs, vals, mode, amount=1.0):
    H, W = tex.shape[:2]
    P = [(uv.x % 1.0 * W, uv.y % 1.0 * H) for uv in uvs]
    xs = [p[0] for p in P]; ys = [p[1] for p in P]
    if max(xs) - min(xs) > W * 0.03 or max(ys) - min(ys) > H * 0.03: return
    x0, x1 = int(min(xs)) - 1, int(max(xs)) + 2; y0, y1 = int(min(ys)) - 1, int(max(ys)) + 2
    (ax, ay), (bx, by), (cx, cy) = P
    den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
    if abs(den) < 1e-9: return
    X, Y = np.meshgrid(np.arange(max(0, x0), min(W, x1)) + 0.5, np.arange(max(0, y0), min(H, y1)) + 0.5)
    w0 = ((by - cy) * (X - cx) + (cx - bx) * (Y - cy)) / den
    w1 = ((cy - ay) * (X - cx) + (ax - cx) * (Y - cy)) / den
    w2 = 1 - w0 - w1
    m = (w0 >= -0.03) & (w1 >= -0.03) & (w2 >= -0.03)
    if not m.any(): return
    t = w0 * vals[0] + w1 * vals[1] + w2 * vals[2]
    m &= t < 1.0
    if not m.any(): return
    iy = (Y[m] - 0.5).astype(int); ix = (X[m] - 0.5).astype(int); k = (1.0 - t[m])[:, None] * amount
    c = tex[iy, ix, :3]
    if mode == "orm":            # matte lids: G=roughness up, B=metal 0
        c2 = c.copy(); c2[:, 1] = np.maximum(c[:, 1], 0.78); c2[:, 2] = 0.0
    elif mode == "wet_orm":      # wet line: glossy
        c2 = c.copy(); c2[:, 1] = 0.38; c2[:, 2] = 0.0
    elif mode == "wet_col":
        c2 = np.tile(np.array([[0.30, 0.27, 0.27]]), (len(c), 1))
    elif mode == "flatn":        # flat tangent-space normal (old slit relief catches the cyan rim light)
        c2 = np.tile(np.array([[0.5, 0.5, 1.0]]), (len(c), 1))
    elif mode == "desat":        # neutralise the old cyan slit tint towards fur grey
        lum = c @ np.array([0.3, 0.59, 0.11]); c2 = np.stack([lum * 1.02, lum, lum * 0.97], 1)
    else:                        # dark lid rim colour (float)
        c2 = np.full_like(c, mode)
    tex[iy, ix, :3] = c * (1 - k) + c2 * k


# ---------------------------------------------------------------- main
def add_eyes(obj, arm, cfg, head_bone="mixamorig:Head"):
    a, bu, bl = cfg.get("a", 0.0165), cfg.get("b_up", 0.0095), cfg.get("b_low", 0.0075)
    a_out = cfg.get("a_out", a)
    tilt = math.radians(cfg.get("tilt_deg", 20.0))
    rim_dark = cfg.get("rim_dark", 0.03)
    R = (a + a_out) * 0.5 * cfg.get("eye_r_ratio", 1.0)
    gaze_m = cfg.get("gaze_m", 2.0)
    iris_deg, pupil_deg = cfg.get("iris_deg", 50.0), cfg.get("pupil_deg", 13.0)
    recess, bulge = cfg.get("iris_recess", 0.55), cfg.get("cornea_bulge", 0.22)
    pct = cfg.get("rim_percentile", 0.7); fall = cfg.get("lid_falloff_m", 0.008)
    mw = obj.matrix_world.copy(); mwi = mw.inverted()
    bm = bmesh.new(); bm.from_mesh(obj.data)
    bm.verts.layers.int.new("eye_tag")      # survives bmesh ops that invalidate python refs
    bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    world = [mw @ v.co for v in bm.verts]
    bvh = BVHTree.FromPolygons(world, [[v.index for v in f.verts] for f in bm.faces])
    uv_layer = bm.loops.layers.uv.active
    color_img = next((i for i in bpy.data.images if i.name.lower().startswith("color")), None)
    orm_img = next((i for i in bpy.data.images if i.name.lower().startswith("orm")), None)
    tex = np.array(color_img.pixels[:], np.float32).reshape(color_img.size[1], color_img.size[0], 4) if color_img else None
    orm = np.array(orm_img.pixels[:], np.float32).reshape(orm_img.size[1], orm_img.size[0], 4) if orm_img else None
    nrm_img = next((i for i in bpy.data.images if i.name.lower().startswith("normal")), None) if cfg.get("flatten_normals", True) else None
    nrm = np.array(nrm_img.pixels[:], np.float32).reshape(nrm_img.size[1], nrm_img.size[0], 4) if nrm_img else None

    sock = bpy.data.materials.get("eye_socket_dark") or bpy.data.materials.new("eye_socket_dark")
    sock.use_nodes = True; sb = sock.node_tree.nodes["Principled BSDF"]
    sb.inputs["Base Color"].default_value = (0.018, 0.013, 0.011, 1); sb.inputs["Roughness"].default_value = 0.55
    if sock.name not in obj.data.materials: obj.data.materials.append(sock)
    sock_idx = list(obj.data.materials).index(sock)
    # 1) midline + symmetric eye frames
    ez = sum(e[1] for e in cfg["eyes"]) / len(cfg["eyes"])
    sl = [p for p in world if abs(p.z - ez) < 0.006 and p.y < -0.02]
    x0 = cfg.get("midline_x", (min(p.x for p in sl) + max(p.x for p in sl)) / 2)
    ex = sum(abs(e[0]) for e in cfg["eyes"]) / len(cfg["eyes"])
    # 0) symmetrize the skin around both eyes: p <- avg(p, mirror(nearest surface point of mirror(p)))
    sym_r0, sym_r1 = cfg.get("sym_inner_m", 0.026), cfg.get("sym_outer_m", 0.042)
    MPx = lambda p: Vector((2 * x0 - p.x, p.y, p.z))
    newpos = {}
    for vv in bm.verts:
        p = world[vv.index]
        if p.y > -0.03: continue
        dd = min(math.hypot(p.x - (x0 + s * ex), p.z - ez) for s in (-1, 1))
        if dd > sym_r1: continue
        hit = bvh.find_nearest(MPx(p))
        if hit[0] is None or (hit[0] - MPx(p)).length > 0.012: continue
        t = 1.0 if dd < sym_r0 else 1 - (dd - sym_r0) / (sym_r1 - sym_r0); t = t * t * (3 - 2 * t)
        newpos[vv] = p.lerp((p + MPx(hit[0])) * 0.5, t)
    for vv, pn in newpos.items(): vv.co = mwi @ pn
    world = [mw @ v.co for v in bm.verts]
    bvh = BVHTree.FromPolygons(world, [[v.index for v in f.verts] for f in bm.faces])
    sym_moved = len(newpos)
    hits = {}
    for s in (-1, 1):
        h = bvh.ray_cast(Vector((x0 + s * ex, -1.0, ez)), Vector((0, 1, 0)))
        if h[0] is None: raise RuntimeError("eye raycast missed")
        n = h[1].normalized(); n = -n if n.y > 0 else n
        hits[s] = (h[0].copy(), n)
    MP = lambda p: Vector((2 * x0 - p.x, p.y, p.z)); MV = lambda d: Vector((-d.x, d.y, d.z))
    cL = (hits[-1][0] + MP(hits[1][0])) / 2; nL = (hits[-1][1] + MV(hits[1][1])).normalized()
    eyes = {-1: (cL, nL), 1: (MP(cL), MV(nL))}
    T = Vector((x0, cL.y - gaze_m, cL.z))                    # convergence point
    frames = {}
    for s, (c, n) in eyes.items():
        lat = Vector((s, 0, 0)); lat = (lat - n * lat.dot(n)).normalized()
        up0 = n.cross(lat).normalized(); up0 = -up0 if up0.z < 0 else up0
        u = (lat * math.cos(tilt) + up0 * math.sin(tilt)).normalized()
        v = n.cross(u).normalized(); v = -v if v.z < 0 else v
        g = (T - c).normalized()
        frames[s] = (c, n, u, v, g)

    def make_inside(c, n, u, v):
        def inside(p, scale=1.0):
            d = p - c; du, dv, dn = d.dot(u), d.dot(v), d.dot(n)
            if dn < -0.02 or dn > 0.02: return 99.0
            b = bu if dv > 0 else bl; aa = a_out if du > 0 else a
            return (du / (aa * scale)) ** 2 + (dv / (b * scale)) ** 2
        return inside
    insides = {s: make_inside(*[frames[s][i] for i in (0, 1, 2, 3)]) for s in frames}

    # 2) rebuild the opening: delete the old (messy) eye area, generate identical clean ring loops on both
    #    sides (left param, right = exact mirror) and zip them to the surrounding skin
    rings = cfg.get("rim_rings", [1.0, 1.07, 1.17, 1.3, 1.41]); N = cfg.get("rim_n", 56); K = cfg.get("rim_cut_scale", 1.45)
    uvl = list(bm.loops.layers.uv.values()); col = list(bm.loops.layers.color.values())
    dl = bm.verts.layers.deform.active
    bm.faces.index_update()
    face_data = []   # original surface for UV / weight lookup
    for f in bm.faces:
        face_data.append(([mw @ l.vert.co for l in f.loops], [[l[L].uv.copy() for L in uvl] for l in f.loops],
                          [[tuple(l[L]) for L in col] for l in f.loops],
                          [dict(l.vert[dl].items()) if dl else {} for l in f.loops], f.material_index))
    obvh = bvh
    # UV islands of the original surface (new faces must sample one island only -> no atlas smear)
    par = list(range(len(face_data)))
    def fnd(x):
        while par[x] != x: par[x] = par[par[x]]; x = par[x]
        return x
    uv0 = uvl[0] if uvl else None
    if uv0 is not None:
        for e in bm.edges:
            lf = e.link_faces
            if len(lf) != 2: continue
            f1, f2 = lf
            def uvat(f, vtx):
                for l in f.loops:
                    if l.vert is vtx: return l[uv0].uv
            ok = all((uvat(f1, vt) - uvat(f2, vt)).length < 1e-5 for vt in e.verts)
            if ok: par[fnd(f1.index)] = fnd(f2.index)
    island = [fnd(i) for i in range(len(face_data))]
    isl_bvh = {}
    def island_bvh(iid):
        if iid not in isl_bvh:
            ids = [i for i in range(len(face_data)) if island[i] == iid]
            pts = []; polys = []
            for i in ids:
                fp = face_data[i][0]; polys.append(list(range(len(pts), len(pts) + len(fp)))); pts += fp
            isl_bvh[iid] = (BVHTree.FromPolygons(pts, polys), ids)
        return isl_bvh[iid]

    def ell(th, sc, aa_, bu_, bl_):
        bb = bu_ if math.sin(th) > 0 else bl_
        return aa_ * sc * math.cos(th), bb * sc * math.sin(th) * (1 - 0.18 * math.cos(th) ** 2)

    cl, nl_, ul, vl, gl = frames[-1]
    left_pos = []
    for sc in rings:
        row = []
        for k in range(N):
            th = 2 * math.pi * k / N
            aa_ = a_out if math.cos(th) > 0 else a
            cu, cv = ell(th, sc, aa_, bu, bl)
            base = cl + ul * cu + vl * cv
            h = obvh.ray_cast(base + nl_ * 0.03, -nl_, 0.06)
            row.append(h[0].copy() if h[0] is not None else base)
        left_pos.append(row)
    for _ in range(cfg.get("ring_smooth_iter", 6)):    # relax Tripo creases (tear-duct ridge) in the outer rings
        new = [r[:] for r in left_pos]
        for r in range(2, len(rings)):
            for k in range(N):
                nb = [left_pos[r][(k - 1) % N], left_pos[r][(k + 1) % N], left_pos[r - 1][k]]
                if r + 1 < len(rings): nb.append(left_pos[r + 1][k])
                avg = sum(nb, Vector()) / len(nb)
                d = avg - left_pos[r][k]
                new[r][k] = left_pos[r][k] + nl_ * d.dot(nl_) * 0.5     # only the depth is relaxed
        left_pos = new
    rims = {}; zip_flip = {}; zip_used = {}
    for s in (-1, 1):
        c, n, u, v, g = frames[s]; inside = insides[s]
        pos = left_pos if s == -1 else [[MP(p) for p in row] for row in left_pos]
        def in_cut(p):
            d = p - c; du, dv, dn = d.dot(u), d.dot(v), d.dot(n)
            if dn < -0.07 or dn > 0.03: return False
            return (du / ((a_out if du > 0 else a) * K)) ** 2 + (dv / ((bu if dv > 0 else bl) * K)) ** 2 < 1.0
        # weld UV-seam splits around the eye (UVs are per-loop, so nothing is lost) -> one clean hole border
        near = [vv for vv in bm.verts if (mw @ vv.co - c).length < 0.05]
        nweld = len(near)
        bmesh.ops.remove_doubles(bm, verts=near, dist=0.00002)
        bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
        nweld -= len([vv for vv in bm.verts if (mw @ vv.co - c).length < 0.05])
        kill = [f for f in bm.faces if any(in_cut(mw @ l.vert.co) for l in f.loops)]
        touched = {vv for f in kill for vv in f.verts}
        bmesh.ops.delete(bm, geom=kill, context="FACES_ONLY")
        bmesh.ops.delete(bm, geom=[vv for vv in bm.verts if not vv.link_faces], context="VERTS")
        # drop small islands left inside the hole (connected pieces with < 30 faces touching it)
        # full flood per component (a capped flood marked faces of big components as seen, so a later start
        # could find a <30 fragment of a big one and delete it -> result depended on set order, run to run)
        isl_seen = set(); small_comps = []
        bm.verts.index_update()
        for f0 in [f for vv in sorted((x for x in touched if x.is_valid), key=lambda x: x.index) for f in vv.link_faces]:
            if f0 in isl_seen: continue
            comp = [f0]; isl_seen.add(f0); st = [f0]
            while st:
                ff = st.pop()
                for e in ff.edges:
                    for f2 in e.link_faces:
                        if f2 not in isl_seen: isl_seen.add(f2); comp.append(f2); st.append(f2)
            if len(comp) < 30: small_comps.append(comp)
        for comp in small_comps:
            if True:
                bmesh.ops.delete(bm, geom=comp, context="FACES_ONLY")
                bmesh.ops.delete(bm, geom=[vv for vv in bm.verts if not vv.link_faces], context="VERTS")
        bm.verts.index_update()
        bnd = {vv for vv in touched if vv.is_valid and vv.is_boundary}
        loops_ = []; seen = set()
        def walk(start, first_skip):
            out_ = []; cur = start; prev = first_skip
            for _ in range(5000):
                nxt = None
                for e in cur.link_edges:
                    if e.is_boundary:
                        o = e.other_vert(cur)
                        if o is not prev and o not in seen: nxt = o; break
                if nxt is None: break
                out_.append(nxt); seen.add(nxt); prev = cur; cur = nxt
            return out_
        for v0 in sorted(bnd, key=lambda x: x.index):
            if v0 in seen: continue
            seen.add(v0)
            fwd = walk(v0, None)
            back = walk(v0, fwd[0] if fwd else None)
            loops_.append(list(reversed(back)) + [v0] + fwd)
        outer = max(loops_, key=lambda L: sum(1 for x in L if x in bnd))

        def mk_vert(p):
            nv = bm.verts.new(mwi @ p)
            return nv
        rv = [[mk_vert(p) for p in row] for row in pos]

        def lookup(p):
            hit = obvh.find_nearest(p)
            fp, fuv, fcol, fdef, fmat = face_data[hit[2]]
            w = interpolate.poly_3d_calc(fp, hit[0])
            return fuv, fcol, fdef, fmat, w
        newf = []

        def face(vs):
            try: f = bm.faces.new(vs)
            except ValueError: return None
            newf.append(f); return f
        for r in range(len(rings) - 1):
            for k in range(N):
                face([rv[r][k], rv[r][(k + 1) % N], rv[r + 1][(k + 1) % N], rv[r + 1][k]])
        # fill the annulus between the hole border and the outermost generated ring (scanfill w/ hole)
        oset = set(outer)
        oedges = [e for e in bm.edges if e.is_boundary and e.verts[0] in oset and e.verts[1] in oset]
        redges = [bm.edges.get((rv[-1][k], rv[-1][(k + 1) % N])) for k in range(N)]
        res = bmesh.ops.triangle_fill(bm, use_beauty=True, use_dissolve=False, edges=oedges + [e for e in redges if e], normal=n)
        filled = [x for x in res["geom"] if isinstance(x, bmesh.types.BMFace)]
        # scanfill also fills the inner ring hole: remove faces whose centre is inside the last ring
        lr = rings[-1]
        inner = [f for f in filled if inside(mw @ f.calc_center_median(), lr) < 0.98]
        bmesh.ops.delete(bm, geom=inner, context="FACES_ONLY")
        # scanfill can fail on folded borders -> deterministic angular zip instead
        still_open = sum(1 for e in redges if e and e.is_valid and e.is_boundary)
        if still_open or cfg.get("rim_zip_always", True):
            bmesh.ops.delete(bm, geom=[f for f in filled if f.is_valid], context="FACES_ONLY")
            def ang(p):
                d = p - c; du, dv = d.dot(u), d.dot(v)
                return math.atan2(dv / (bu if dv > 0 else bl), du / (a_out if du > 0 else a))
            oa = [ang(mw @ vv.co) for vv in outer]
            tot = sum(((oa[(k + 1) % len(oa)] - oa[k] + math.pi) % (2 * math.pi)) - math.pi for k in range(len(oa)))
            if tot < 0: outer.reverse(); oa.reverse()
            k0 = min(range(len(oa)), key=lambda k: abs(((oa[k] + math.pi) % (2 * math.pi)) - math.pi))
            outer = outer[k0:] + outer[:k0]; oa = oa[k0:] + oa[:k0]
            un = [oa[0]]
            for x in oa[1:]: un.append(un[-1] + (((x - un[-1] + math.pi) % (2 * math.pi)) - math.pi))
            last = rv[-1]; thr = [2 * math.pi * k / N for k in range(N)]
            # ring param angle (in the same normalised ellipse space): theta itself
            thu = [t if t >= un[0] - 1e-9 else t + 2 * math.pi for t in thr]
            order = sorted(range(N), key=lambda k: thu[k]); thu = [thu[k] for k in order]; last = [last[k] for k in order]
            i_ = j_ = 0; m = len(outer); filled = []
            while i_ < m or j_ < N:
                no = un[i_ + 1] if i_ + 1 < m else un[0] + 2 * math.pi
                nr = thu[j_ + 1] if j_ + 1 < N else thu[0] + 2 * math.pi
                if j_ >= N or (i_ < m and no <= nr):
                    f = face([outer[i_ % m], last[j_ % N], outer[(i_ + 1) % m]]); i_ += 1
                else:
                    f = face([outer[i_ % m], last[j_ % N], last[(j_ + 1) % N]]); j_ += 1
                if f: filled.append(f)
            zip_used[s] = still_open
        tag = bm.verts.layers.int.get("eye_tag")
        off = 0 if s == -1 else 500000
        for vv in bm.verts:
            if vv[tag] < 0: vv[tag] = 0
        for r_, row in enumerate(rv):
            for k_, vv in enumerate(row): vv[tag] = 1 + off + r_ * 1000 + k_
        for vv in oset: vv[tag] = -1
        fl = [f for f in filled if f.is_valid]
        bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
        rv = [[None] * N for _ in rings]; oset = set()
        for vv in bm.verts:
            t_ = vv[tag]
            if off < t_ <= off + 1000 * len(rings) and (t_ - 1 - off) % 1000 < N: rv[(t_ - 1 - off) // 1000][(t_ - 1 - off) % 1000] = vv
            elif t_ < 0: oset.add(vv)
        ringset = {vv for row in rv for vv in row}
        newf = [f for f in bm.faces if f.is_valid and (any(vv in ringset for vv in f.verts) or
                any(vv in oset for vv in f.verts) and inside(mw @ f.calc_center_median(), K) < 1.0)]
        nf_set = set(newf)
        # midpoints from the subdivision also need attributes
        newverts = {vv for f in newf for vv in f.verts if vv not in oset}
        bm.normal_update(); flips = 0
        for f in newf:
            if (mw.to_3x3() @ f.normal).dot(n) < 0: f.normal_flip(); flips += 1
            f.smooth = True
        bm.normal_update()
        # attributes for the new verts / loops
        cache = {}
        side_iid = island[obvh.find_nearest(c)[2]]          # one UV island per eye: continuous, paintable
        for f in newf:
            iid = side_iid
            ib, ids = island_bvh(iid)
            for l in f.loops:
                key = l.vert
                if key not in cache: cache[key] = lookup(mw @ l.vert.co)
                hit = ib.find_nearest(mw @ l.vert.co)
                fd = face_data[ids[hit[2]]]
                fuv = fd[1]; w = interpolate.poly_3d_calc(fd[0], hit[0])
                fcol, fdef, fmat = fd[2], fd[3], fd[4]
                for li, L in enumerate(uvl):
                    uv = Vector((0.0, 0.0))
                    for kk, wk in enumerate(w): uv += fuv[kk][li] * wk
                    l[L].uv = uv
                kmax = max(range(len(w)), key=lambda kk: w[kk])
                for li, L in enumerate(col):
                    if fcol[kmax]: l[L] = fcol[kmax][li]
            f.material_index = cache[f.loops[0].vert][3]
        if dl:
            for vv in newverts:
                if True:
                    fuv, fcol, fdef, fmat, w = cache.get(vv) or lookup(mw @ vv.co)
                    acc = {}
                    for kk, wk in enumerate(w):
                        for gi, gw in fdef[kk].items(): acc[gi] = acc.get(gi, 0.0) + gw * wk
                    for gi, gw in acc.items(): vv[dl][gi] = gw
        # lid margin (rim -> first ring): matte dark socket material -> no lit/unpainted white strip under the lid
        if cfg.get("margin_socket", True):
            r0 = set(rv[0])
            for f in newf:
                if f.is_valid and sum(1 for x in f.verts if x in r0) >= 2: f.material_index = sock_idx
        bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
        rims[s] = rv[0]; zip_flip[s] = (flips, len(outer), len(loops_), nweld)
    shards_removed = {s: zip_flip[s] for s in zip_flip}
    tag = bm.verts.layers.int.get("eye_tag")
    rims = {-1: [None] * N, 1: [None] * N}
    for vv in bm.verts:
        t_ = vv[tag]
        if 1 <= t_ <= N: rims[-1][t_ - 1] = vv
        elif 500001 <= t_ <= 500000 + N: rims[1][t_ - 500001] = vv
    rims = {k: [x for x in r if x is not None and x.is_valid] for k, r in rims.items()}
    # 3) ball depth: centre S = c - g*s_; s_ = percentile of what the rim points need (|p-S| >= R + m), shared L/R
    def need_s(p, c, g, m):
        lo, hi = -R, 4 * R
        if (p - (c - g * hi)).length < R + m: return hi
        if (p - (c - g * lo)).length >= R + m: return lo
        for _ in range(30):
            mid = (lo + hi) / 2
            if (p - (c - g * mid)).length >= R + m: hi = mid
            else: lo = mid
        return hi
    allneed = []
    for s in (-1, 1):
        c, n, u, v, g = frames[s]
        allneed += [need_s(mw @ vv.co, c, g, 0.0008) for vv in rims[s]]
    allneed.sort()
    s_need = allneed[min(len(allneed) - 1, int(len(allneed) * pct))]
    # apex of the ball (S + g*R) sits `protrude_m` in front of the mean rim plane (along g), shared L/R
    rim_g = [(mw @ vv.co - frames[s][0]).dot(frames[s][4]) for s in (-1, 1) for vv in rims[s]]
    mean_g = sum(rim_g) / len(rim_g)
    prot = cfg.get("protrude_m", 0.0035)
    s_ = R - mean_g - prot          # S = c - g*s_  ->  apex = c + g*(R - s_) = c + g*(mean_g + prot)
    s_ = max(s_, min(s_need, R))     # never closer than half-sunk
    # pupil must stay behind the cornea plane of the rim: keep the ball front <= rim front
    centres = {s: frames[s][0] - frames[s][4] * s_ for s in frames}
    # lids drape over the ball where it would poke through (radial push), soft falloff around
    moved = 0; clean_rep = {}
    rim_gap = cfg.get("rim_gap_m", 0.0003); rim_max = cfg.get("rim_max_move_m", 0.0025)
    for s in (-1, 1):
        c, n, u, v, g = frames[s]; S = centres[s]; inside = insides[s]
        region = [vv for vv in bm.verts if inside(mw @ vv.co, 2.6) < 1.0]
        # rim sits ON the ball (no sclera strip / see-through gap); neighbours follow with a soft falloff
        rimset = set(rims[s]); kd = KDTree(len(rims[s])); deltas = []
        for k, vv in enumerate(rims[s]):
            p = mw @ vv.co; dl = S + (p - S).normalized() * (R + rim_gap) - p
            if dl.length > rim_max: dl = dl.normalized() * rim_max      # corners: socket covers the rest
            deltas.append(dl); kd.insert(p, k); vv.co = mwi @ (p + dl)
        kd.balance()
        rfall = cfg.get("rim_falloff_m", 0.0035)
        for vv in region:
            if vv in rimset: continue
            p = mw @ vv.co; acc = Vector(); wsum = 0.0
            for (_, k, dist) in kd.find_n(p, 3):
                if dist < rfall:
                    t = 1 - dist / rfall; w = t * t * (3 - 2 * t); acc += deltas[k] * w; wsum += 1
            if wsum: vv.co = mwi @ (p + acc / wsum)
        pushes = []
        for vv in region:
            pw = mw @ vv.co; d = (pw - S).length
            if d < R + 0.0006:
                pushes.append((vv, pw.copy(), R + 0.0006 - d))
        ids = {id(vv) for vv, _, _ in pushes}
        def out_of_ball(pw, rr):
            if inside(pw) < 1.69:                       # ring zone: radial (lid wraps the ball)
                return S + (pw - S).normalized() * rr
            d = pw - S; b_ = d.dot(n); c_ = d.length_squared - rr * rr   # elsewhere: straight forward
            return pw + n * (-b_ + math.sqrt(max(0.0, b_ * b_ - c_)))
        for vv, pw, dd in pushes:
            vv.co = mwi @ out_of_ball(pw, R + 0.0006); moved += 1
        for vv in region:
            if id(vv) in ids: continue
            pw = mw @ vv.co; best = 0.0
            for (_, pp, dd) in pushes:
                dist = (pw - pp).length
                if dist < fall:
                    t = 1 - dist / fall; best = max(best, dd * t * t * (3 - 2 * t))
            if best > 0:
                dirn = (pw - S).normalized() if inside(pw) < 1.69 else n
                vv.co = mwi @ (pw + dirn * best); moved += 1
        # un-poke: big faces whose centre / edge midpoints still cut into the ball get pushed out
        rimset2 = set(rims[s]); margin = R + 0.0006
        reg_f = [f for f in bm.faces if inside(mw @ f.calc_center_median(), 2.6) < 1.0 and f.material_index != sock_idx]
        for _ in range(8):
            hitn = 0
            for f in reg_f:
                vs = [mw @ x.co for x in f.verts]
                samples = [sum(vs, Vector()) / len(vs)] + [(vs[k] + vs[(k + 1) % len(vs)]) / 2 for k in range(len(vs))]
                dmin = min((q - S).length for q in samples)
                if dmin < margin:
                    hitn += 1
                    for x in f.verts:
                        if x in rimset2: continue
                        p = mw @ x.co
                        if inside(p) > 3.0: continue          # never drag the coarse outer skin (flaps)
                        x.co = mwi @ (p + n * min(margin - dmin, 0.003))   # forward, not sideways
            if not hitn: break
        # cleanup (eyes3): folded lid shards -> flip backfacing skin faces, relax the lid annulus (Laplacian,
        # rim pinned), then push anything that ended up inside the ball back out radially
        cl_scale = cfg.get("clean_scale", 2.3); cl_iter = cfg.get("clean_iter", 12); cl_fac = cfg.get("clean_factor", 0.5)
        cfaces = [f for f in bm.faces if f.material_index != sock_idx and inside(mw @ f.calc_center_median(), cl_scale) < 1.0]
        bm.normal_update(); nflip = 0
        for f in cfaces:
            if (mw.to_3x3() @ f.normal).dot(n) < -0.15: f.normal_flip(); nflip += 1
        cverts = {x for f in cfaces for x in f.verts if x not in rimset2}
        wts = {}
        for x in cverts:
            q = inside(mw @ x.co)
            r_ = math.sqrt(q) if q < 98 else 99.0
            t = 1.0 - max(0.0, min(1.0, (r_ - 1.0) / (cl_scale - 1.0)))
            wts[x] = t * t * (3 - 2 * t)
        for _ in range(cl_iter):
            newp = {}
            for x, wv in wts.items():
                if wv <= 0 or not x.link_edges: continue
                avg = sum((mw @ e.other_vert(x).co for e in x.link_edges), Vector()) / len(x.link_edges)
                pw = mw @ x.co; newp[x] = pw + (avg - pw) * (cl_fac * wv)
            for x, pw in newp.items(): x.co = mwi @ pw
        for x in cverts:
            pw = mw @ x.co; d = (pw - S).length
            if d < R + 0.0008: x.co = mwi @ (S + (pw - S).normalized() * (R + 0.0008))
        bm.normal_update()
        nflip2 = 0
        for f in cfaces:
            if f.is_valid and (mw.to_3x3() @ f.normal).dot(n) < -0.15: f.normal_flip(); nflip2 += 1
        clean_rep[s] = (nflip, len(cverts), nflip2)
        # socket: extrude the rim inwards onto the ball (dark, no see-through in oblique views)
        rim_set = set(rims[s])
        redges = [e for e in bm.edges if e.is_boundary and e.verts[0] in rim_set and e.verts[1] in rim_set]
        if redges:
            ext = bmesh.ops.extrude_edge_only(bm, edges=redges)
            for f in [x for x in ext["geom"] if isinstance(x, bmesh.types.BMFace)]: f.material_index = sock_idx
            for nv in [x for x in ext["geom"] if isinstance(x, bmesh.types.BMVert)]:
                p = mw @ nv.co
                nv.co = mwi @ (S + (p - S).normalized() * (R * 0.96))
            for f in [x for x in ext["geom"] if isinstance(x, bmesh.types.BMFace)]:
                fc = mw @ f.calc_center_median(); axis = S + g * (fc - S).dot(g)
                if (mw.to_3x3() @ f.normal).dot(axis - fc) < 0: f.normal_flip()
            bm.normal_update()

    # 4) eyeball + cornea for the LEFT eye, right = exact mirror
    c, n, u, v, g = frames[-1]; S = centres[-1]
    upw = Vector((0, 0, 1)); y_ax = (upw - g * upw.dot(g)).normalized(); x_ax = y_ax.cross(g).normalized()
    Rot = Matrix((x_ax, y_ax, g)).transposed().to_4x4()
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=1.0)
    ball = bpy.context.active_object; ball.name = "eye_L"; bpy.ops.object.shade_smooth()
    ci = math.cos(math.radians(iris_deg))
    for vtx in ball.data.vertices:          # recessed iris under the cornea
        if vtx.co.z > ci:
            vtx.co.z = ci + (vtx.co.z - ci) * (1 - recess)
    uot = _u_of_theta(ball.data)
    ball.matrix_world = Matrix.Translation(S) @ Rot @ Matrix.Scale(R, 4)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    img = _eye_texture("eye_wolf_amber_tex", cfg.get("iris", [0.85, 0.52, 0.10]), iris_deg, pupil_deg, uot)
    ball.data.materials.append(_eye_material("eye_wolf_amber", img))
    bpy.ops.mesh.primitive_uv_sphere_add(segments=64, ring_count=32, radius=1.0)
    cor = bpy.context.active_object; cor.name = "eye_cornea_L"; bpy.ops.object.shade_smooth()
    bmc = bmesh.new(); bmc.from_mesh(cor.data)
    cut = math.cos(math.radians(iris_deg + 6))
    bmesh.ops.delete(bmc, geom=[vv for vv in bmc.verts if vv.co.z < cut], context="VERTS")
    for vv in bmc.verts:
        t = max(0.0, (vv.co.z - ci) / (1 - ci)); vv.co *= 1.006; vv.co.z += bulge * t * t
    bmc.to_mesh(cor.data); bmc.free()
    cor.matrix_world = Matrix.Translation(S) @ Rot @ Matrix.Scale(R, 4)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    cor.data.materials.append(_cornea_material("eye_cornea_clear"))
    # clip ball + cornea to the rim cone (eyes3): whatever lies outside the lid opening (seen from S) can only
    # poke through the skin (dark crescents / cyan cornea fringe), never be seen through the opening
    ball_clip = None
    clip_m = math.radians(cfg.get("ball_clip_margin_deg", 5.0))
    if rims[-1] and clip_m > 0:
        rp = []
        for vv in rims[-1]:
            d = (mw @ vv.co - S).normalized()
            rp.append((math.atan2(d.dot(y_ax), d.dot(x_ax)), math.acos(max(-1.0, min(1.0, d.dot(g))))))
        rp.sort()
        az = [x[0] for x in rp]; al = [x[1] for x in rp]
        az = [az[-1] - 2 * math.pi] + az + [az[0] + 2 * math.pi]; al = [al[-1]] + al + [al[0]]
        def alpha_at(a_):
            for k in range(len(az) - 1):
                if az[k] <= a_ <= az[k + 1]:
                    t = (a_ - az[k]) / max(1e-9, az[k + 1] - az[k]); return al[k] * (1 - t) + al[k + 1] * t
            return al[0]
        ball_clip = []
        for ob in (ball, cor):
            bmb = bmesh.new(); bmb.from_mesh(ob.data); M = ob.matrix_world
            dead = []
            for vv in bmb.verts:
                d = ((M @ vv.co) - S).normalized()
                ang = math.acos(max(-1.0, min(1.0, d.dot(g))))
                if ang > alpha_at(math.atan2(d.dot(y_ax), d.dot(x_ax))) + clip_m: dead.append(vv)
            ball_clip.append(len(dead))
            bmesh.ops.delete(bmb, geom=dead, context="VERTS")
            bmb.to_mesh(ob.data); bmb.free(); ob.data.update()
        ball_clip.append([round(math.degrees(min(al)), 1), round(math.degrees(max(al)), 1)])
    ball_r = _mirror_obj(ball, "eye_R", x0); cor_r = _mirror_obj(cor, "eye_cornea_R", x0)
    for ob in (ball, cor, ball_r, cor_r):
        vg = ob.vertex_groups.new(name=head_bone); vg.add(list(range(len(ob.data.vertices))), 1.0, "REPLACE")
        mod = ob.modifiers.new("Armature", "ARMATURE"); mod.object = arm
        m0 = ob.matrix_world.copy(); ob.parent = arm; ob.matrix_world = m0

    # 5) skin textures: de-tint, matte lids, black rims, wet lower-lid line
    if tex is not None and uv_layer is not None:
        H_, W_ = tex.shape[:2]; samp = []
        for f in bm.faces:
            for l in f.loops:
                q0 = min(insides[s](mw @ l.vert.co) for s in (-1, 1))
                if 4.0 < q0 < 6.5:
                    uv = l[uv_layer].uv; samp.append(tex[int(uv.y % 1 * H_) % H_, int(uv.x % 1 * W_) % W_, :3])
        fur_col = tuple(float(x) for x in np.median(np.array(samp), 0)) if samp else (0.8, 0.8, 0.8)
        lum = sum(fur_col) / 3; fur_col = (lum * 1.01, lum, lum * 0.98)
        neutral_amt = cfg.get("neutral_amt", 0.75); desat_span = cfg.get("desat_span", 1.4); desat_full = cfg.get("desat_full", 1.0)
        neutral_span = cfg.get("neutral_span", 0.85)
        wet_amt = cfg.get("wet_amt", 0.5); low_span = cfg.get("rim_low_span", 0.34)
        for s in (-1, 1):
            c, n, u, v, g = frames[s]; inside = insides[s]
            for f in bm.faces:
                q = [inside(mw @ l.vert.co) for l in f.loops]
                if min(q) > max(3.2, (desat_full + desat_span) ** 2, (1.05 + neutral_span) ** 2): continue
                uvs = [l[uv_layer].uv.copy() for l in f.loops]
                dv = [(mw @ l.vert.co - c).dot(v) for l in f.loops]
                rimv = [max(0.0, min(1.0, (math.sqrt(x) - 1.0) / (0.20 if d > 0 else low_span))) if x < 98 else 1.0 for x, d in zip(q, dv)]
                band = [max(0.0, min(1.0, (math.sqrt(x) - desat_full) / desat_span)) if x < 98 else 1.0 for x in q]
                nband = [max(0.0, min(1.0, (math.sqrt(x) - 1.05) / neutral_span)) if x < 98 else 1.0 for x in q]
                wet = [(1.0 if (x >= 98 or d > -0.002) else min(1.0, abs(math.sqrt(x) - 1.03) / 0.05)) for x, d in zip(q, dv)]
                for i in range(1, len(uvs) - 1):
                    tri = (uvs[0], uvs[i], uvs[i + 1]); ix = (0, i, i + 1)
                    _raster(tex, tri, [band[j] for j in ix], "desat")
                    _raster(tex, tri, [nband[j] for j in ix], fur_col, neutral_amt)
                    if orm is not None:
                        _raster(orm, tri, [band[j] for j in ix], "orm")
                    if nrm is not None:
                        _raster(nrm, tri, [band[j] for j in ix], "flatn")
                    _raster(tex, tri, [rimv[j] for j in ix], rim_dark)
                    if wet_amt > 0:   # glossy grey wet line reads as a white strip under rim lights -> 0 = matte dark rim
                        _raster(tex, tri, [wet[j] for j in ix], "wet_col", wet_amt)
                        if orm is not None:
                            _raster(orm, tri, [wet[j] for j in ix], "wet_orm", 0.8)
                    elif orm is not None:
                        _raster(orm, tri, [rimv[j] for j in ix], "orm")
    # close any remaining small skin holes around the eyes (Tripo slit leftovers), island-consistent UVs
    holes_closed = 0; hole_dbg = []
    for sd in (-1, 1):
        ins = insides[sd]; n_ = frames[sd][1]
        he = [e for e in bm.edges if e.is_boundary and not any(f.material_index == sock_idx for f in e.link_faces)
              and ins(mw @ ((e.verts[0].co + e.verts[1].co) / 2), 2.4) < 1.0]
        if not he: continue
        # connected boundary chains; fill only small closed ones
        hs = set(he); groups = []
        while hs:
            st = [hs.pop()]; grp = [st[0]]
            while st:
                e0 = st.pop()
                for vx in e0.verts:
                    for e2 in vx.link_edges:
                        if e2 in hs: hs.discard(e2); grp.append(e2); st.append(e2)
            groups.append(grp)
        small = []
        for grp in groups:
            per = sum(e.calc_length() for e in grp) * mw.to_scale()[0]
            closed = all(sum(1 for e2 in vx.link_edges if e2 in set(grp)) == 2 for e in grp for vx in e.verts)
            hole_dbg.append((sd, len(grp), round(per, 4), closed))
            if closed and per < cfg.get("hole_max_perimeter_m", 0.03): small += grp
        if not small: continue
        res = bmesh.ops.holes_fill(bm, edges=small, sides=0)
        hf = res["faces"]
        if not hf: continue
        tri = bmesh.ops.triangulate(bm, faces=hf)["faces"]
        bm.normal_update()
        for f in tri:
            holes_closed += 1
            if (mw.to_3x3() @ f.normal).dot(n_) < 0: f.normal_flip()
            f.smooth = True; f.material_index = 0
            iid = island[obvh.find_nearest(frames[sd][0])[2]]
            ib, ids = island_bvh(iid)
            for l in f.loops:
                hit = ib.find_nearest(mw @ l.vert.co); fd = face_data[ids[hit[2]]]
                w = interpolate.poly_3d_calc(fd[0], hit[0])
                for li, L in enumerate(uvl):
                    uv = Vector((0.0, 0.0))
                    for kk, wk in enumerate(w): uv += fd[1][kk][li] * wk
                    l[L].uv = uv
    # cracks (eyes3): open Tripo flap edges near the eyes (not rim / socket) are snapped onto the nearest
    # surface that is not their own face -> no see-through slit into the head
    crack_snapped = 0
    if cfg.get("crack_snap_m", 0.006) > 0:
        allrim = set(rims[-1]) | set(rims[1])
        for sd in (-1, 1):
            cc = frames[sd][0]
            bvs = {x for e in bm.edges if e.is_boundary and not any(f.material_index == sock_idx for f in e.link_faces)
                   for x in e.verts if x not in allrim and (mw @ x.co - cc).length < cfg.get("crack_radius_m", 0.05)}
            if not bvs: continue
            bm.faces.ensure_lookup_table()
            tb = BVHTree.FromBMesh(bm)
            sc_ = mw.to_scale()[0]; rng_ = cfg.get("crack_snap_m", 0.006) / sc_
            moves = {}
            for x in bvs:
                own = {f.index for f in x.link_faces}
                best = None
                for (loc, nor, fi, dist) in tb.find_nearest_range(x.co, rng_):
                    if fi in own or fi is None: continue
                    if any(fv in x.link_faces[0].verts for fv in bm.faces[fi].verts) if x.link_faces else False: continue
                    if best is None or dist < best[1]: best = (loc, dist)
                if best is not None: moves[x] = best[0]
            for x, loc in moves.items(): x.co = loc; crack_snapped += 1
    # rigid lids (eyes3): the balls are 100% Head; skin around the eyes gets Head weight too (smooth falloff),
    # otherwise neck/jaw influence moves the lids relative to the ball in animation -> poke-through / jagged clip edge
    head_rigid = 0
    dlay = bm.verts.layers.deform.active
    hg = obj.vertex_groups.get(head_bone)
    r_in, r_out = cfg.get("head_rigid_in", 2.6), cfg.get("head_rigid_out", 4.0)
    if dlay is not None and hg is not None and r_out > r_in:
        for vv in bm.verts:
            p = mw @ vv.co
            q = min(f(p) for f in insides.values())
            r_ = math.sqrt(q) if q < 98 else 99.0
            if r_ >= r_out: continue
            t = 1.0 - max(0.0, min(1.0, (r_ - r_in) / (r_out - r_in))); t = t * t * (3 - 2 * t)
            w = vv[dlay]
            tot = sum(w.values()) or 1.0
            new = {gi: gw / tot * (1 - t) for gi, gw in w.items()}
            new[hg.index] = new.get(hg.index, 0.0) + t
            for gi in list(w.keys()): del w[gi]
            for gi, gw in new.items():
                if gw > 1e-4: w[gi] = gw
            head_rigid += 1
    diag = {}
    bm.normal_update()

    for sd in (-1, 1):
        ins = insides[sd]; rs = set(rims[sd]); n_ = frames[sd][1]
        be = [e for e in bm.edges if e.is_boundary and not (e.verts[0] in rs and e.verts[1] in rs)
              and ins(mw @ ((e.verts[0].co + e.verts[1].co) / 2), 2.2) < 1.0]
        bf = [f for f in bm.faces if ins(mw @ f.calc_center_median(), 2.2) < 1.0 and (mw.to_3x3() @ f.normal).dot(n_) < -0.2]
        diag[sd] = (len(be), len(bf))
    protect = set()
    for vv in bm.verts:
        p = mw @ vv.co
        if any(f(p, 1.6) < 1.0 for f in insides.values()): protect.add(vv.index)
    bm.to_mesh(obj.data); bm.free()
    if "eye_tag" in obj.data.attributes: obj.data.attributes.remove(obj.data.attributes["eye_tag"])
    obj.data.update()
    if tex is not None: color_img.pixels[:] = tex.ravel(); color_img.pack()
    if orm is not None: orm_img.pixels[:] = orm.ravel(); orm_img.pack()
    if nrm is not None: nrm_img.pixels[:] = nrm.ravel(); nrm_img.pack()

    # report: symmetry + convergence
    SL, SR = centres[-1], centres[1]; gL, gR = frames[-1][4], frames[1][4]
    sym_err = (Vector((2 * x0 - SR.x, SR.y, SR.z)) - SL).length
    # closest approach of the two gaze rays
    w0 = SL - SR; aa_, bb_, cc_ = gL.dot(gL), gL.dot(gR), gR.dot(gR); dd_, ee_ = gL.dot(w0), gR.dot(w0)
    den = aa_ * cc_ - bb_ * bb_
    tL = (bb_ * ee_ - cc_ * dd_) / den if abs(den) > 1e-12 else 0
    conv = SL + gL * tL
    report = {"midline_x": round(x0, 4), "radius_m": round(R, 4), "depth_s_m": round(s_, 4), "rim_mean_g_m": round(mean_g, 4), "protrude_m": prot,
              "centre_L": [round(t, 4) for t in SL], "centre_R": [round(t, 4) for t in SR],
              "mirror_error_mm": round(sym_err * 1000, 3),
              "gaze_L": [round(t, 3) for t in gL], "gaze_R": [round(t, 3) for t in gR],
              "convergence_point": [round(t, 3) for t in conv], "convergence_dist_m": round((conv - (SL + SR) / 2).length, 2),
              "inward_deg_each": round(math.degrees(math.atan2(abs(gL.x), -gL.y)), 2),
              "lid_verts_moved": moved, "rim_shards_removed": [shards_removed[-1], shards_removed[1]], "sym_verts": sym_moved, "open_edges_backfaces": [diag[-1], diag[1]], "holes_closed_tris": holes_closed, "zip_fallback": zip_used, "hole_loops": hole_dbg, "rim_verts": [len(rims[-1]), len(rims[1])], "clean": [clean_rep.get(-1), clean_rep.get(1)], "ball_clip": ball_clip, "crack_snapped": crack_snapped, "head_rigid_verts": head_rigid}
    return protect, report
