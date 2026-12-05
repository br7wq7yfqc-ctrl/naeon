"""Erase a duplicated painted decal (Tripo doubled Ursus' red shoulder X into 'XX').
cfg["decal_erase"]: {"min": [x,y,z], "max": [x,y,z], "keep": "front"|"none", "red_ratio": 1.5, "red_min": 0.18}
Rest-pose world box (hero faces -Y). Faces in the box whose texels are red are split into two groups along Y (k-means);
'front' keeps the group with the smaller Y and erases the other. Erased texels (inside those faces' UV triangles,
red only) are replaced by the median non-red colour sampled from the same faces. Returns a report."""
import bpy
import numpy as np


def _dil(M, it):
    M = M.copy()
    for _ in range(it):
        D = M.copy(); D[1:] |= M[:-1]; D[:-1] |= M[1:]; D[:, 1:] |= M[:, :-1]; D[:, :-1] |= M[:, 1:]; M = D
    return M


def binary_ring(M):
    return _dil(M, 4) & ~M


def erase(obj, arm, dc):
    arm.data.pose_position = "REST"; bpy.context.view_layer.update()
    img = next(i for i in bpy.data.images if i.name.lower().startswith("color"))
    W, H = img.size; C = np.array(img.pixels[:], np.float32).reshape(H, W, 4)
    me = obj.data; uvl = me.uv_layers.active.data; mw = obj.matrix_world
    lo = np.array(dc["min"]); hi = np.array(dc["max"]); rr = dc.get("red_ratio", 1.5); rmin = dc.get("red_min", 0.18)
    def isred(c): return (c[..., 0] > rmin) & (c[..., 0] > rr * c[..., 1]) & (c[..., 0] > rr * c[..., 2])
    red = []; ctr = []
    for p in me.polygons:
        c = np.array(mw @ p.center)
        if not ((c >= lo).all() and (c <= hi).all()): continue
        tri = [(uvl[li].uv.x % 1 * W, uvl[li].uv.y % 1 * H) for li in p.loop_indices]
        hit = any(isred(C[int(y) % H, int(x) % W]) for x, y in tri) or isred(C[int(sum(t[1] for t in tri) / len(tri)) % H, int(sum(t[0] for t in tri) / len(tri)) % W])
        if hit: red.append(p.index); ctr.append(c)
    if len(red) < 4: return {"red_faces": len(red)}
    ctr = np.array(ctr); y = ctr[:, 1]
    c0, c1 = y.min(), y.max()
    for _ in range(20):
        lab = np.abs(y - c0) > np.abs(y - c1); c0, c1 = y[~lab].mean(), y[lab].mean() if lab.any() else c1
    erase_ids = [red[i] for i in range(len(red)) if (lab[i] if dc.get("keep", "front") == "front" else True)]
    groove = None
    if dc.get("smooth"):   # engraved outline of the erased copy is geometry: relax the mesh around the erased faces
        ec = np.array([np.array(mw @ me.polygons[i].center) for i in erase_ids]); cen = ec.mean(0)
        rad = float(np.linalg.norm(ec - cen, axis=1).max()) + dc["smooth"].get("margin", 0.02)
        wts = {}
        for v in me.vertices:
            d = float(np.linalg.norm(np.array(mw @ v.co) - cen))
            if d < rad: t = 1 - d / rad; wts[v.index] = min(1.0, 1.6 * t)
        groove = {"centre": [round(float(x), 3) for x in cen], "radius": round(rad, 3), "verts": smooth_verts(obj, wts, dc["smooth"].get("iter", 10), dc["smooth"].get("fac", 0.5))}
    # dilate to neighbouring faces in the box (the X strokes bleed over face borders)
    ev = {v for i in erase_ids for v in me.polygons[i].vertices}
    keep_ids = set(red) - set(erase_ids)
    kv = {v for i in keep_ids for v in me.polygons[i].vertices}          # kept X + 1-ring: never touched
    keep_faces = [p for p in me.polygons if set(p.vertices) & kv]
    faces = [p for p in me.polygons if set(p.vertices) & ev and not set(p.vertices) & kv]
    prot = np.zeros((H, W), bool)
    for p in keep_faces:
        px = _face_px(p, uvl, W, H)
        if px is not None: prot[px] = True
    samples = []; n = 0; masks = []; flat = []
    for p in faces:
        tri = np.array([(uvl[li].uv.x % 1 * W, uvl[li].uv.y % 1 * H) for li in p.loop_indices])
        x0, y0 = np.floor(tri.min(0)).astype(int) - 2; x1, y1 = np.ceil(tri.max(0)).astype(int) + 2
        if x1 - x0 > W * 0.05 or y1 - y0 > H * 0.05: continue
        blk = C[max(0, y0):y1, max(0, x0):x1, :3]
        m = isred(blk)
        samples.append(blk[~m].reshape(-1, 3))
    fill = np.median(np.concatenate(samples), 0) if samples else np.array([0.5, 0.5, 0.5])
    for p in faces:
        tri = np.array([(uvl[li].uv.x % 1 * W, uvl[li].uv.y % 1 * H) for li in p.loop_indices])
        x0, y0 = np.floor(tri.min(0)).astype(int) - 2; x1, y1 = np.ceil(tri.max(0)).astype(int) + 2
        if x1 - x0 > W * 0.05 or y1 - y0 > H * 0.05: continue
        sl = (slice(max(0, y0), y1), slice(max(0, x0), x1))
        blk = C[sl[0], sl[1], :3]; m = (isred(blk) | (blk[..., 0] > 1.2 * blk[..., 1]) & (blk[..., 0] > 0.1)) & ~prot[sl[0], sl[1]]
        blk[m] = fill; C[sl[0], sl[1], :3] = blk; n += int(m.sum())
        M = np.zeros((H, W), bool); M[sl[0], sl[1]] = m; masks.append(M) if m.any() else None
    img.pixels[:] = C.ravel(); img.pack()
    # flatten the erased strokes in the normal map and ORM AO too (otherwise the X stays as an engraved ghost)
    if masks and dc.get("flatten", True):
        Mall = np.logical_or.reduce(masks)
        Mall = _dil(Mall, dc.get("flat_dilate", 3))
        for im2 in bpy.data.images:
            nm = im2.name.lower()
            if not (nm.startswith("normal") or nm.startswith("orm")) or tuple(im2.size) != (W, H): continue
            A = np.array(im2.pixels[:], np.float32).reshape(H, W, 4)
            if nm.startswith("normal"): A[Mall, 0] = 0.5; A[Mall, 1] = 0.5; A[Mall, 2] = 1.0
            else:
                rg = binary_ring(Mall); A[Mall, 0] = np.median(A[rg, 0]) if rg.any() else 1.0
            im2.pixels[:] = A.ravel(); im2.pack(); flat.append(im2.name)
    arm.data.pose_position = "POSE"
    return {"red_faces": len(red), "erased_faces": len(faces), "kept_faces": len(keep_ids), "texels": n, "groups_y": [round(float(c0), 3), round(float(c1), 3)], "fill": [round(float(x), 3) for x in fill], "flattened": flat, "groove": groove}


def _face_px(p, uvl, W, H):
    """(rows, cols) of texels inside the face's UV polygon (fan triangulated); None if it wraps/huge."""
    t = np.array([(uvl[li].uv.x % 1 * W, uvl[li].uv.y % 1 * H) for li in p.loop_indices])
    x0, y0 = np.floor(t.min(0)).astype(int); x1, y1 = np.ceil(t.max(0)).astype(int) + 1
    if x1 - x0 > W * 0.05 or y1 - y0 > H * 0.05: return None
    xs, ys = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5); inside = np.zeros(xs.shape, bool)
    for i in range(1, len(t) - 1):
        a, b, c = t[0], t[i], t[i + 1]
        d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(d) < 1e-9: continue
        l1 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / d
        l2 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / d
        e = 0.6 / max(1.0, np.abs(t.max(0) - t.min(0)).max())   # ~half-texel slack against seams
        inside |= (l1 >= -e) & (l2 >= -e) & (l1 + l2 <= 1 + e)
    r, c = np.nonzero(inside)
    return (r + y0) % H, (c + x0) % W


def fur_matte(obj, mc, arm=None):
    """Felix: Tripo baked the fur as metallic/glossy. Texels of fur-mask faces (vertex colour 'fur' > thr):
    roughness >= rough_min, metal <= metal_max (ORM: G rough, B metal)."""
    me = obj.data; att = me.color_attributes.get("fur")
    if att is None: return {"err": "no fur attr"}
    if arm is not None: arm.data.pose_position = "REST"; bpy.context.view_layer.update()
    fv = np.array([d.color[3] for d in att.data])   # fur weight lives in alpha (hero_fur_mask)
    zmin = mc.get("z_min"); mw = obj.matrix_world
    img = next(i for i in bpy.data.images if i.name.lower().startswith("orm"))
    W, H = img.size; O = np.array(img.pixels[:], np.float32).reshape(H, W, 4); uvl = me.uv_layers.active.data
    thr = mc.get("thr", 0.5); n = 0; nf = 0
    for p in me.polygons:
        su = mc.get("strip_u")
        in_strip = su is not None and np.mean([uvl[li].uv.x for li in p.loop_indices]) > su
        if fv[list(p.vertices)].mean() < thr and not in_strip and not (zmin is not None and (mw @ p.center).z > zmin): continue
        px = _face_px(p, uvl, W, H)
        if px is None: continue
        O[px[0], px[1], 1] = np.maximum(O[px[0], px[1], 1], mc.get("rough_min", 0.8))
        O[px[0], px[1], 2] = np.minimum(O[px[0], px[1], 2], mc.get("metal_max", 0.05)); n += len(px[0]); nf += 1
    img.pixels[:] = O.ravel(); img.pack()
    if arm is not None: arm.data.pose_position = "POSE"
    return {"faces": nf, "texels": n}


def tone_erase(obj, arm, regions):
    """Paint out dark streaks (Ursus tear tracks/scar) or a light streak (Medoed nose bridge) in Color.
    region: {"c":[x,z], "rx":.., "z":[zlo,zhi], "hole":r (skip faces within r of c, e.g. the eye), "y_max":..,
    "mode":"dark"|"light", "k":1.35 (outlier factor vs region median luminance), "blend":0.85}"""
    arm.data.pose_position = "REST"; bpy.context.view_layer.update()
    img = next(i for i in bpy.data.images if i.name.lower().startswith("color"))
    W, H = img.size; C = np.array(img.pixels[:], np.float32).reshape(H, W, 4)
    me = obj.data; uvl = me.uv_layers.active.data; mw = obj.matrix_world; rep = []
    for rg in regions:
        cx, cz = rg["c"]; pxs = []
        for p in me.polygons:
            w = mw @ p.center
            if abs(w.x - cx) > rg["rx"] or not (rg["z"][0] <= w.z <= rg["z"][1]) or w.y > rg.get("y_max", 0.0) or w.y < rg.get("y_min", -9): continue
            if rg.get("hole") and ((w.x - cx) ** 2 + (w.z - cz) ** 2) ** 0.5 < rg["hole"]: continue
            px = _face_px(p, uvl, W, H)
            if px is not None: pxs.append(px)
        if not pxs: rep.append(0); continue
        R = np.concatenate([a[0] for a in pxs]); Cc = np.concatenate([a[1] for a in pxs])
        col = C[R, Cc, :3]; lum = col @ np.array([0.299, 0.587, 0.114]); k = rg.get("k", 1.35)
        med = np.percentile(lum, rg.get("ref_pct", 50))   # light streak covering most of the region: use a low percentile
        if "abs" in rg: bad = lum < rg["abs"] if rg.get("mode", "dark") == "dark" else lum > rg["abs"]
        else: bad = lum < med / k if rg.get("mode", "dark") == "dark" else lum > med * k
        if rg.get("grow"): bad = _grow_mask(bad, R, Cc, rg["grow"])
        good = col[~bad]; fill = np.median(good, 0) if len(good) else col.mean(0)
        b = rg.get("blend", 0.85)
        scaled = col[bad] * (med / np.maximum(lum[bad], 1e-3))[:, None]
        C[R[bad], Cc[bad], :3] = np.clip(b * fill + (1 - b) * scaled, 0, 1)
        rep.append({"n": int(bad.sum()), "of": int(len(lum)), "lum_p10_50_90": [round(float(x), 3) for x in np.percentile(lum, [10, 50, 90])]})
    img.pixels[:] = C.ravel(); img.pack(); arm.data.pose_position = "POSE"
    return rep


def _grow_mask(bad, R, Cc, it):
    """dilate a per-sample mask by `it` texels (via a scratch 2D map over the sampled texels' bounding box)"""
    r0, c0 = R.min(), Cc.min(); M = np.zeros((R.max() - r0 + 1 + 2 * it, Cc.max() - c0 + 1 + 2 * it), bool)
    M[R[bad] - r0 + it, Cc[bad] - c0 + it] = True; M = _dil(M, it)
    return bad | M[R - r0 + it, Cc - c0 + it]


def rough_regions(obj, arm, regions):
    """Raise roughness (ORM G) / cap metal (B) on the texels of faces inside regions (same selector as tone_erase)."""
    arm.data.pose_position = "REST"; bpy.context.view_layer.update()
    img = next(i for i in bpy.data.images if i.name.lower().startswith("orm"))
    W, H = img.size; O = np.array(img.pixels[:], np.float32).reshape(H, W, 4)
    me = obj.data; uvl = me.uv_layers.active.data; mw = obj.matrix_world; rep = []
    for rg in regions:
        cx, cz = rg["c"]; n = 0
        for p in me.polygons:
            w = mw @ p.center
            if abs(w.x - cx) > rg["rx"] or not (rg["z"][0] <= w.z <= rg["z"][1]) or w.y > rg.get("y_max", 0.0) or w.y < rg.get("y_min", -9): continue
            if rg.get("hole") and ((w.x - cx) ** 2 + (w.z - cz) ** 2) ** 0.5 < rg["hole"]: continue
            px = _face_px(p, uvl, W, H)
            if px is None: continue
            O[px[0], px[1], 1] = np.maximum(O[px[0], px[1], 1], rg.get("min", 0.85))
            if "metal_max" in rg: O[px[0], px[1], 2] = np.minimum(O[px[0], px[1], 2], rg["metal_max"])
            n += len(px[0])
        rep.append(n)
    img.pixels[:] = O.ravel(); img.pack(); arm.data.pose_position = "POSE"
    return rep


def smooth_verts(obj, weights, it=6, fac=0.5):
    """Weighted Laplacian relaxation of mesh vertices (rest pose). weights: {vertex_index: 0..1}.
    Coincident vertices (UV-seam / shard duplicates) are welded into one group and move together, so no cracks open."""
    me = obj.data; n = len(me.vertices); co = np.empty(n * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    _, gid = np.unique(np.round(co * 2e4).astype(np.int64), axis=0, return_inverse=True); gid = gid.ravel()
    gw = {}
    for v, w in weights.items(): gw[gid[v]] = max(gw.get(gid[v], 0.0), w)
    adj = {}
    for e in me.edges:
        a, b = gid[e.vertices[0]], gid[e.vertices[1]]
        if a == b: continue
        if a in gw: adj.setdefault(a, set()).add(b)
        if b in gw: adj.setdefault(b, set()).add(a)
    gpos = np.zeros((gid.max() + 1, 3)); gpos[gid] = co
    adjl = {g: np.array(sorted(x)) for g, x in adj.items()}
    for _ in range(it):
        new = gpos.copy()
        for g, nb in adjl.items():
            new[g] = gpos[g] + (gpos[nb].mean(0) - gpos[g]) * fac * gw[g]
        gpos = new
    aff = np.isin(gid, np.array(list(adjl)))
    co[aff] = gpos[gid[aff]]
    me.vertices.foreach_set("co", co.ravel()); me.update()
    return int(aff.sum())


def smooth_regions(obj, regions):
    """Geometry smoothing in world-space balls (feather flaps etc.).
    region: {"c":[x,y,z], "r":.., "iter":6, "fac":0.5, "excl":[[x0,y0,z0],[x1,y1,z1]] (optional box kept untouched)}"""
    me = obj.data; mw = obj.matrix_world; rep = []
    for rg in regions:
        c = np.array(rg["c"]); r = rg["r"]; w = {}
        for v in me.vertices:
            p = np.array(mw @ v.co); d = np.linalg.norm(p - c)
            if d >= r: continue
            if rg.get("excl") and all(rg["excl"][0][i] <= p[i] <= rg["excl"][1][i] for i in range(3)): continue
            t = 1 - d / r; w[v.index] = t * t * (3 - 2 * t)
        rep.append(smooth_verts(obj, w, rg.get("iter", 6), rg.get("fac", 0.5)) if w else 0)
    return rep

