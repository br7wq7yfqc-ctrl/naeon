"""Realistic wolf nose pad for Tripo heroes (Blender, called from hero_rigged_process.py when cfg has "nose").
- finds the nose tip (most forward head vertex) and the dark nose-pad vertices around it;
- densifies the pad and sculpts two comma-shaped nostrils (dents along -normal);
- rasterises the pad into the textures with interpolated 3D positions and writes:
  Color: dark leathery pad (cellular 'cobblestone' pattern), black nostrils;
  ORM:   roughness ~0.42-0.55 (moist but not glossy), metal 0, AO in the nostrils;
  NormalGL: tangent-space bump from the same pattern + nostril rims.
cfg["nose"]: {"radius": 0.045, "lum_max": 0.36, "nostril_dx": 0.0105, "nostril_dz": -0.0055, "nostril_rx": 0.005,
 "nostril_rz": 0.0028, "nostril_tilt_deg": -25, "nostril_depth": 0.0028, "cell_m": 0.0011, "rough": 0.46}
Returns (protect_vertex_indices, report)."""
import bpy, bmesh, math
import numpy as np
from mathutils import Vector


def _img(prefix):
    i = next((i for i in bpy.data.images if i.name.lower().startswith(prefix)), None)
    if i is None: return None, None
    W, H = i.size
    return i, np.array(i.pixels[:], dtype=np.float32).reshape(H, W, 4)


def _cellular(P, cell):
    """F1, F2 distances (in cell units) of 3D points P (N,3) to jittered cell feature points."""
    q = P / cell
    base = np.floor(q).astype(np.int64)
    f1 = np.full(len(P), 9.0); f2 = np.full(len(P), 9.0)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                h = (c[:, 0] * 73856093) ^ (c[:, 1] * 19349663) ^ (c[:, 2] * 83492791)
                rnd = np.stack([((h * k) % 1000003) / 1000003.0 for k in (1, 7919, 104729)], 1)
                d = np.linalg.norm(q - (c + rnd), axis=1)
                f2 = np.where(d < f1, f1, np.minimum(f2, d)); f1 = np.minimum(f1, d)
    return f1, f2


def add_nose(obj, cfg):
    nc = cfg.get("nose", {})
    radius = nc.get("radius", 0.045); lum_max = nc.get("lum_max", 0.36)
    mw = obj.matrix_world; mwi = mw.inverted()
    cimg, C = _img("color"); oimg, O = _img("orm"); nimg, N = _img("normal")
    H, W = C.shape[:2]
    bm = bmesh.new(); bm.from_mesh(obj.data); bm.verts.ensure_lookup_table()
    uvl = bm.loops.layers.uv.active
    ztop = max((mw @ v.co).z for v in bm.verts)
    zmin_head = nc.get("head_z_min", ztop * 0.838)    # 1.55 m on the 1.85 m wolf; relative for the other heroes
    head = [v for v in bm.verts if (mw @ v.co).z > zmin_head]
    tipv = min(head, key=lambda v: (mw @ v.co).y); tip = (mw @ tipv.co).copy()

    def vlum(v):
        l = v.link_loops
        if not l: return 1.0
        uv = l[0][uvl].uv
        px = int((uv.x % 1.0) * (W - 1)); py = int((uv.y % 1.0) * (H - 1))
        return float(C[py, px, :3].mean())

    def is_nose(v):
        p = mw @ v.co
        return ((p - tip).length < radius and p.y < tip.y + 0.045 and p.z > tip.z + nc.get("z_min_rel", -0.022)
                and vlum(v) < lum_max)

    # 1) densify the pad (2 passes)
    for _ in range(2):
        faces = [f for f in bm.faces if sum(1 for v in f.verts if is_nose(v)) >= 2]
        edges = list({e for f in faces for e in f.edges})
        if edges: bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=True)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bm.verts.ensure_lookup_table(); bm.normal_update()
    nose_v = [v for v in bm.verts if is_nose(v)]
    # optional: relax lumpy Tripo pad geometry before the nostrils are sculpted (pad border pinned)
    for _ in range(nc.get("smooth_iter", 0)):
        inner = [v for v in nose_v if all(is_nose(e.other_vert(v)) for e in v.link_edges)]
        bmesh.ops.smooth_vert(bm, verts=inner, factor=0.5, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bm.normal_update()
    # 2) nostrils: comma-ish ellipses left/right of the tip, below it, on forward-facing pad verts
    dx, dz = nc.get("nostril_dx", 0.0105), nc.get("nostril_dz", -0.0055)
    rx, rz = nc.get("nostril_rx", 0.005), nc.get("nostril_rz", 0.0028)
    tilt = math.radians(nc.get("nostril_tilt_deg", -25)); depth = nc.get("nostril_depth", 0.0028)

    def nostril(p):
        best = 9.0
        for s in (-1, 1):
            cx, cz = tip.x + s * dx, tip.z + dz
            x, z = p.x - cx, p.z - cz
            t = tilt * s
            xr = x * math.cos(t) + z * math.sin(t); zr = -x * math.sin(t) + z * math.cos(t)
            # comma: wider at the medial end
            wid = rz * (1.25 if xr * s < 0 else 0.8)
            best = min(best, math.sqrt((xr / rx) ** 2 + (zr / wid) ** 2))
        return best
    dented = 0
    for v in nose_v:
        p = mw @ v.co; nw = (mw.to_3x3() @ v.normal).normalized()
        if nw.y > -0.25: continue
        e = nostril(p)
        if e < 1.35:
            t = max(0.0, min(1.0, (1.35 - e) / 0.6))
            v.co = mwi @ (p - nw * depth * t * t * (3 - 2 * t)); dented += 1
    bm.to_mesh(obj.data)
    # 3) texture pass: rasterise pad faces with 3D positions and per-vertex pad weight
    me = obj.data
    vw = {v.index: 1.0 for v in nose_v}
    # wider region (any colour) for the ORM fix: kills the glossy cyan band on the nose bridge
    rw = {v.index: max(0.0, min(1.0, (radius * 0.95 - (mw @ v.co - tip).length) / (radius * 0.25))) for v in bm.verts}
    tris_uv, tris_p, tris_w, tris_r = [], [], [], []
    for f in bm.faces:
        ws = [vw.get(v.index, 0.0) for v in f.verts]
        rs = [rw[v.index] for v in f.verts]
        if max(ws) == 0 and max(rs) == 0: continue
        uvs = [l[uvl].uv.copy() for l in f.loops]; ps = [mw @ l.vert.co for l in f.loops]
        for i in range(1, len(uvs) - 1):
            tris_uv.append((uvs[0], uvs[i], uvs[i + 1])); tris_p.append((ps[0], ps[i], ps[i + 1]))
            tris_w.append((ws[0], ws[i], ws[i + 1])); tris_r.append((rs[0], rs[i], rs[i + 1]))
    bm.free()
    PX, PY, PP, PW, PR = [], [], [], [], []
    for uvs, ps, ws, rs in zip(tris_uv, tris_p, tris_w, tris_r):
        A = np.array([[u.x % 1.0 * W, u.y % 1.0 * H] for u in uvs])
        if np.ptp(A[:, 0]) > W * 0.05 or np.ptp(A[:, 1]) > H * 0.05: continue
        x0, y0 = np.floor(A.min(0)).astype(int) - 1; x1, y1 = np.ceil(A.max(0)).astype(int) + 1
        xs, ys = np.meshgrid(np.arange(max(0, x0), min(W, x1)) + 0.5, np.arange(max(0, y0), min(H, y1)) + 0.5)
        (ax, ay), (bx, by), (cx, cy) = A
        den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(den) < 1e-9: continue
        w0 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / den
        w1 = ((cy - ay) * (xs - cx) + (ax - cx) * (ys - cy)) / den
        w2 = 1 - w0 - w1
        tol = -0.06   # paint a little past the triangle edge: no light seams at UV island borders
        m = (w0 >= tol) & (w1 >= tol) & (w2 >= tol)
        if not m.any(): continue
        b = np.stack([w0[m], w1[m], w2[m]], 1)
        b = np.clip(b, 0, None); b /= b.sum(1, keepdims=True)
        P3 = b @ np.array([tuple(p) for p in ps]); Wt = b @ np.array(ws)
        PX.append(xs[m].astype(int)); PY.append(ys[m].astype(int)); PP.append(P3); PW.append(Wt); PR.append(b @ np.array(rs))
    if not PX:
        return set(), {"nose": "no pad pixels"}
    PX = np.concatenate(PX); PY = np.concatenate(PY); PP = np.concatenate(PP); PW = np.clip(np.concatenate(PW), 0, 1)
    PR = np.clip(np.concatenate(PR), 0, 1)
    PW = PW * PW * (3 - 2 * PW)
    f1, f2 = _cellular(PP, nc.get("cell_m", 0.0011))
    crease = np.clip((f2 - f1) / 0.18, 0, 1)            # 0 in the grooves between cobbles
    bumpv = 1.0 - np.clip(f1, 0, 1) ** 1.5               # domed cobbles
    nos = np.array([nostril(Vector(p)) for p in PP])
    hole = np.clip((1.0 - nos) / 0.25, 0, 1)             # nostril opening
    rim = np.clip(1 - np.abs(nos - 1.08) / 0.18, 0, 1)   # raised nostril rim
    # Color (linear): dark warm-grey leather, grooves darker, nostrils near-black
    base = np.array([0.040, 0.036, 0.038])
    col = base[None, :] * (0.72 + 0.45 * bumpv[:, None] * crease[:, None])
    col = col * (1 - 0.95 * hole[:, None]) + 0.006 * hole[:, None]
    # neutralise the cyan tint around the pad (desaturate towards fur grey)
    cur = C[PY, PX, :3]; lum = cur @ np.array([0.3, 0.59, 0.11])
    kr = (PR * (1 - PW))[:, None]
    C[PY, PX, :3] = cur * (1 - kr) + np.stack([lum * 1.02, lum, lum * 0.97], 1) * kr
    k = (PW * 0.9)[:, None]
    C[PY, PX, :3] = C[PY, PX, :3] * (1 - k) + col * k
    if O is not None:
        r = nc.get("rough", 0.46)
        rough = r - 0.05 * bumpv * crease + 0.10 * (1 - crease) + 0.15 * hole
        O[PY, PX, 1] = O[PY, PX, 1] * (1 - PW) + rough * PW
        O[PY, PX, 2] = O[PY, PX, 2] * (1 - PW)
        O[PY, PX, 0] = np.minimum(O[PY, PX, 0], 1 - 0.75 * hole * PW)
        O[PY, PX, 1] = np.maximum(O[PY, PX, 1], nc.get("bridge_rough", 0.45) * PR)   # matte bridge (no glossy streak)
        O[PY, PX, 2] = O[PY, PX, 2] * (1 - PR)
    if N is not None:
        # height field on a local pixel grid -> tangent-space gradient (GL: +x = +u, +y = +v)
        hgt = (0.6 * bumpv * crease + 0.4 * crease) - 1.6 * hole + 0.6 * rim
        x0, y0 = PX.min(), PY.min()
        G = np.zeros((PY.max() - y0 + 1, PX.max() - x0 + 1), np.float32); M = np.zeros_like(G)
        G[PY - y0, PX - x0] = hgt; M[PY - y0, PX - x0] = 1
        gy, gx = np.gradient(G)
        my, mx = np.gradient(M)
        ok = (np.abs(mx) + np.abs(my)) == 0
        gx = np.where(ok, gx, 0); gy = np.where(ok, gy, 0)
        s = nc.get("normal_strength", 0.9)
        n = N[PY, PX, :3] * 2 - 1
        sw = s * PW * (1 - 0.8 * hole)
        n[:, 0] -= gx[PY - y0, PX - x0] * sw
        n[:, 1] -= gy[PY - y0, PX - x0] * sw
        n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-8
        N[PY, PX, :3] = n * 0.5 + 0.5
    for img, arr in ((cimg, C), (oimg, O), (nimg, N)):
        if img is not None and arr is not None:
            img.pixels[:] = arr.ravel(); img.pack()
    protect = {v.index for v in obj.data.vertices if (mw @ v.co - tip).length < radius * 0.8}
    return protect, {"tip": [round(t, 4) for t in tip], "pad_verts": len(nose_v), "nostril_verts": dented,
                     "pad_pixels": int(len(PX))}
