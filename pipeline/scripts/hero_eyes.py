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
        c2 = c.copy(); c2[:, 1] = 0.12; c2[:, 2] = 0.0
    elif mode == "wet_col":
        c2 = np.tile(np.array([[0.30, 0.27, 0.27]]), (len(c), 1))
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
    bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    world = [mw @ v.co for v in bm.verts]
    bvh = BVHTree.FromPolygons(world, [[v.index for v in f.verts] for f in bm.faces])
    uv_layer = bm.loops.layers.uv.active
    color_img = next((i for i in bpy.data.images if i.name.lower().startswith("color")), None)
    orm_img = next((i for i in bpy.data.images if i.name.lower().startswith("orm")), None)
    tex = np.array(color_img.pixels[:], np.float32).reshape(color_img.size[1], color_img.size[0], 4) if color_img else None
    orm = np.array(orm_img.pixels[:], np.float32).reshape(orm_img.size[1], orm_img.size[0], 4) if orm_img else None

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

    # 2) densify, cut, snap rim (both sides; same almond in mirrored frames)
    rims = {}
    for s in (-1, 1):
        c, n, u, v, g = frames[s]; inside = insides[s]
        for _ in range(2):
            loc = [f for f in bm.faces if inside(mw @ f.calc_center_median(), 2.0) < 1.0]
            edges = list({e for f in loc for e in f.edges})
            if edges: bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=True)
            bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
        kill = [f for f in bm.faces if inside(mw @ f.calc_center_median()) < 1.0]
        bmesh.ops.delete(bm, geom=kill, context="FACES_ONLY")
        bmesh.ops.delete(bm, geom=[vv for vv in bm.verts if not vv.link_faces], context="VERTS")
        bm.verts.ensure_lookup_table()
    for s in (-1, 1):
        c, n, u, v, g = frames[s]; inside = insides[s]
        rim_v = []
        for vv in [vv for vv in bm.verts if vv.is_boundary and inside(mw @ vv.co) < 2.5]:
            d = mw @ vv.co - c; du, dv, dn = d.dot(u), d.dot(v), d.dot(n)
            b = bu if dv > 0 else bl; aa = a_out if du > 0 else a
            th = math.atan2(dv / b, du / aa); bb = bu if math.sin(th) > 0 else bl
            cu = aa * math.cos(th); cv = bb * math.sin(th) * (1 - 0.18 * math.cos(th) ** 2)
            vv.co = mwi @ (c + u * cu + v * cv + n * dn); rim_v.append(vv)
        rims[s] = rim_v
        rimset = set(rim_v)
        ring = [vv for vv in bm.verts if vv not in rimset and not vv.is_boundary and inside(mw @ vv.co, 1.0) < 3.2]
        for _ in range(4):
            bmesh.ops.smooth_vert(bm, verts=ring, factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)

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
    moved = 0
    for s in (-1, 1):
        c, n, u, v, g = frames[s]; S = centres[s]; inside = insides[s]
        region = [vv for vv in bm.verts if inside(mw @ vv.co, 2.6) < 1.0]
        pushes = []
        for vv in region:
            pw = mw @ vv.co; d = (pw - S).length
            if d < R + 0.0006:
                pushes.append((vv, pw.copy(), R + 0.0006 - d))
        ids = {id(vv) for vv, _, _ in pushes}
        for vv, pw, dd in pushes:
            vv.co = mwi @ (S + (pw - S).normalized() * (R + 0.0006)); moved += 1
        for vv in region:
            if id(vv) in ids: continue
            pw = mw @ vv.co; best = 0.0
            for (_, pp, dd) in pushes:
                dist = (pw - pp).length
                if dist < fall:
                    t = 1 - dist / fall; best = max(best, dd * t * t * (3 - 2 * t))
            if best > 0:
                vv.co = mwi @ (pw + (pw - S).normalized() * best); moved += 1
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
    cut = math.cos(math.radians(iris_deg + 10))
    bmesh.ops.delete(bmc, geom=[vv for vv in bmc.verts if vv.co.z < cut], context="VERTS")
    for vv in bmc.verts:
        t = max(0.0, (vv.co.z - ci) / (1 - ci)); vv.co *= 1.012; vv.co.z += bulge * t * t
    bmc.to_mesh(cor.data); bmc.free()
    cor.matrix_world = Matrix.Translation(S) @ Rot @ Matrix.Scale(R, 4)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    cor.data.materials.append(_cornea_material("eye_cornea_clear"))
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
        neutral_amt = cfg.get("neutral_amt", 0.75)
        for s in (-1, 1):
            c, n, u, v, g = frames[s]; inside = insides[s]
            for f in bm.faces:
                q = [inside(mw @ l.vert.co) for l in f.loops]
                if min(q) > 3.2: continue
                uvs = [l[uv_layer].uv.copy() for l in f.loops]
                dv = [(mw @ l.vert.co - c).dot(v) for l in f.loops]
                rimv = [max(0.0, min(1.0, (math.sqrt(x) - 1.0) / 0.20)) if x < 98 else 1.0 for x in q]
                band = [max(0.0, min(1.0, (math.sqrt(x) - 1.0) / 1.4)) if x < 98 else 1.0 for x in q]
                nband = [max(0.0, min(1.0, (math.sqrt(x) - 1.05) / 0.85)) if x < 98 else 1.0 for x in q]
                wet = [(1.0 if (x >= 98 or d > -0.002) else min(1.0, abs(math.sqrt(x) - 1.03) / 0.05)) for x, d in zip(q, dv)]
                for i in range(1, len(uvs) - 1):
                    tri = (uvs[0], uvs[i], uvs[i + 1]); ix = (0, i, i + 1)
                    _raster(tex, tri, [band[j] for j in ix], "desat")
                    _raster(tex, tri, [nband[j] for j in ix], fur_col, neutral_amt)
                    if orm is not None:
                        _raster(orm, tri, [band[j] for j in ix], "orm")
                    _raster(tex, tri, [rimv[j] for j in ix], rim_dark)
                    _raster(tex, tri, [wet[j] for j in ix], "wet_col", 0.5)
                    if orm is not None:
                        _raster(orm, tri, [wet[j] for j in ix], "wet_orm", 0.8)
    protect = set()
    for vv in bm.verts:
        p = mw @ vv.co
        if any(f(p, 1.6) < 1.0 for f in insides.values()): protect.add(vv.index)
    bm.to_mesh(obj.data); bm.free(); obj.data.update()
    if tex is not None: color_img.pixels[:] = tex.ravel(); color_img.pack()
    if orm is not None: orm_img.pixels[:] = orm.ravel(); orm_img.pack()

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
              "lid_verts_moved": moved, "sym_verts": sym_moved, "rim_verts": [len(rims[-1]), len(rims[1])]}
    return protect, report
