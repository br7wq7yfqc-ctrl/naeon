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
        sm = dc["smooth"]
        rad = float(sm.get("radius", np.linalg.norm(ec - cen, axis=1).max() + sm.get("margin", 0.02))); core = float(sm.get("core", 0.0))
        if "centre" in sm: cen = np.array(sm["centre"])
        wts = {}
        for v in me.vertices:
            d = float(np.linalg.norm(np.array(mw @ v.co) - cen))
            if d < rad:
                if core: t = min(1.0, (rad - d) / max(rad - core, 1e-6)); wts[v.index] = t * t * (3 - 2 * t)
                else: wts[v.index] = min(1.0, 1.6 * (1 - d / rad))
        groove = {"centre": [round(float(x), 3) for x in cen], "radius": round(rad, 3), "verts": smooth_verts(obj, wts, sm.get("iter", 10), sm.get("fac", 0.5), sm.get("taubin", False), sm.get("normal_only", False), renormal=sm.get("renormal", True))}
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
    inpaint_info = None
    if dc.get("inpaint"):   # the baked outline of the erased copy is neutral grey/white AO: inpaint every texel of the patch (diffusion + matched grain)
        inpaint_info = _inpaint_patch(obj, dc["inpaint"], prot)
    arm.data.pose_position = "POSE"
    return {"red_faces": len(red), "erased_faces": len(faces), "kept_faces": len(keep_ids), "texels": n, "groups_y": [round(float(c0), 3), round(float(c1), 3)], "fill": [round(float(x), 3) for x in fill], "flattened": flat, "groove": groove, "inpaint": inpaint_info}


def _inpaint_patch(obj, ic, prot):
    """Colour: Laplace diffusion from the ring + grain sampled from the ring; Normal: flat; ORM: ring medians.
    Faces within ic.radius of ic.centre (world, rest pose); processed per UV island group (the plate can sit in several islands)."""
    me = obj.data; uvl = me.uv_layers.active.data; mw = obj.matrix_world; cen = np.array(ic["centre"]); R = ic["radius"]; depth = ic.get("depth", 0.06)
    imgs = {k: next(i for i in bpy.data.images if i.name.lower().startswith(k) and i.size[0] >= 2048) for k in ("color", "normal", "orm")}
    W, H = imgs["color"].size; A = {k: np.array(im.pixels[:], np.float32).reshape(H, W, 4) for k, im in imgs.items()}
    Cc = A["color"]; redl = (Cc[..., 0] > 1.1 * Cc[..., 1]) & (Cc[..., 0] > 1.1 * Cc[..., 2]) & (Cc[..., 0] > 0.1)
    items = []   # (px, inner)
    for p in me.polygons:
        c = np.array(mw @ p.center); d = np.linalg.norm(c - cen)
        if d > ic.get("red_reach", 2.0) * R or c[0] > cen[0] + depth: continue
        px = _face_px(p, uvl, W, H)
        if px is not None and len(px[0]): items.append((px, d <= R))
    groups = []   # [bbox, [items]] merged on padded bbox overlap
    for px, inner in items:
        bb = [px[0].min() - 48, px[0].max() + 48, px[1].min() - 48, px[1].max() + 48]; mine = [(px, inner)]
        for g in list(groups):
            if bb[0] <= g[0][1] and bb[1] >= g[0][0] and bb[2] <= g[0][3] and bb[3] >= g[0][2]:
                mine += g[1]; groups.remove(g); bb = [min(bb[0], g[0][0]), max(bb[1], g[0][1]), min(bb[2], g[0][2]), max(bb[3], g[0][3])]
        groups.append([bb, mine])
    rng = np.random.default_rng(7); out = {"groups": len(groups), "texels": 0, "red_left": 0}
    gfill = None
    if ic.get("flat_fill", True):   # one plate colour for every island: median of the clean plate texels around the patch
        ring_px = []
        for bb, its in groups:
            y0, y1, x0, x1 = max(0, bb[0]), min(H, bb[1] + 1), max(0, bb[2]), min(W, bb[3] + 1)
            m = np.zeros((y1 - y0, x1 - x0), bool)
            for px, inner in its:
                if inner: m[px[0] - y0, px[1] - x0] = True
            r_ = _dil(m, 10) & ~_dil(m, 3) & ~prot[y0:y1, x0:x1] & ~redl[y0:y1, x0:x1]
            ring_px.append(Cc[y0:y1, x0:x1, :3][r_])
        ring_px = np.concatenate(ring_px) if ring_px else np.zeros((0, 3))
        if len(ring_px):
            lum = ring_px @ np.array([.299, .587, .114]); sel = (lum > np.percentile(lum, 20)) & (lum < np.percentile(lum, 80))
            gfill = np.median(ring_px[sel], 0); out["fill"] = [round(float(x), 3) for x in gfill]
    for bb, its in groups:
        y0, y1, x0, x1 = max(0, bb[0]), min(H, bb[1] + 1), max(0, bb[2]), min(W, bb[3] + 1)
        m = np.zeros((y1 - y0, x1 - x0), bool); m2 = np.zeros_like(m)
        for px, inner in its:
            (m if inner else m2)[px[0] - y0, px[1] - x0] = True
        pr = prot[y0:y1, x0:x1]
        out["prot_inner"] = out.get("prot_inner", 0) + int((m & pr).sum())
        m = _dil(m, ic.get("dilate", 3)) & (~pr if ic.get("use_prot", False) else True)   # kept X is >0.1 m away: prot is only for the red halo ring
        m |= _dil(m2 & redl[y0:y1, x0:x1], 2) & m2 & ~pr
        rr = redl[y0:y1, x0:x1] & ~pr   # red strokes bleed into the island gutter beyond the face texels: take every red texel within reach of the patch
        m |= _dil(_dil(m, ic.get("red_gutter", 30)) & rr, 3) & ~pr
        if not m.any(): continue
        ring = _dil(m, 8) & ~m & ~pr
        cc = Cc[y0:y1, x0:x1, :3]; ring &= ~((cc[..., 0] > 1.08 * cc[..., 1]) & (cc[..., 0] > 0.1))
        if not ring.any(): continue
        heal = None
        if ic.get("heal"):   # keep plate grain/gradient: replace only the outline/red texels (outliers vs a normalised-convolution baseline)
            cov = np.zeros_like(m)
            for px, inner in its: cov[px[0] - y0, px[1] - x0] = True
            ccol = Cc[y0:y1, x0:x1, :3]; isr = (ccol[..., 0] > 1.08 * ccol[..., 1]) & (ccol[..., 0] > 0.1)
            valid = (cov | ring) & ~_dil(isr, 3) & ~pr
            def nconv(arr, v, k, passes=4):
                num = arr * v[..., None]; den = v.astype(np.float32)
                for _ in range(passes):
                    # separable box blur via cumulative sums
                    for ax in (0, 1):
                        cs = np.cumsum(np.pad(num, [(k, k) if i == ax else (0, 0) for i in range(num.ndim)], mode="edge"), axis=ax); 
                        num = (np.take(cs, np.arange(k, k + num.shape[ax]) + k // 2, axis=ax) - np.take(cs, np.arange(k, k + num.shape[ax]) - k // 2 - 1, axis=ax)) / k
                        cd = np.cumsum(np.pad(den, [(k, k) if i == ax else (0, 0) for i in range(den.ndim)], mode="edge"), axis=ax)
                        den = (np.take(cd, np.arange(k, k + den.shape[ax]) + k // 2, axis=ax) - np.take(cd, np.arange(k, k + den.shape[ax]) - k // 2 - 1, axis=ax)) / k
                return num / np.maximum(den, 1e-4)[..., None]
            base = nconv(ccol.astype(np.float32), valid.astype(np.float32), ic.get("heal_k", 15))
            lum = ccol @ np.array([.299, .587, .114]); dev = np.abs(lum - base @ np.array([.299, .587, .114]))
            thr = max(ic.get("heal_thr", 0.045), 3 * float(np.median(dev[ring])))
            out0 = (dev > thr) | isr
            valid2 = valid & ~_dil(out0, 2)
            base = nconv(ccol.astype(np.float32), valid2.astype(np.float32), ic.get("heal_k", 15))
            mo = _dil(out0 & m, ic.get("heal_dilate", 3)) & m
            heal = (mo, base)
            out["heal_texels"] = out.get("heal_texels", 0) + int(mo.sum())
        donor = None
        if ic.get("clone", True):   # clone Color+Normal+ORM from a clean spot of the same island (keeps plate grain/dirt); flat fill when none fits
            cov = np.zeros_like(m)
            for px, inner in its: cov[px[0] - y0, px[1] - x0] = True
            bad = _dil(m, 8) | _dil(redl[y0:y1, x0:x1], 3) | pr
            clean = cov & ~bad; idx = np.nonzero(m); best = None
            cands = sorted(((dy, dx) for dy in range(-260, 261, 10) for dx in range(-260, 261, 10) if max(abs(dy), abs(dx)) >= 30), key=lambda t: t[0] ** 2 + t[1] ** 2)
            tried = 0
            for dy, dx in cands:
                sy, sx = idx[0] + dy, idx[1] + dx
                if sy.min() < 0 or sx.min() < 0 or sy.max() >= clean.shape[0] or sx.max() >= clean.shape[1]: continue
                if clean[sy, sx].mean() < 0.985: continue
                sd = float(Cc[y0:y1, x0:x1, :3][sy, sx].std()); tried += 1
                if best is None or sd < best[0]: best = (sd, dy, dx)
                if tried >= 6: break
            if best: donor = (idx[0] + best[1], idx[1] + best[2]); out["cloned"] = out.get("cloned", 0) + 1
        al = m.astype(np.float32)
        for _ in range(ic.get("feather", 4)): al = (al + np.roll(al, 1, 0) + np.roll(al, -1, 0) + np.roll(al, 1, 1) + np.roll(al, -1, 1)) / 5
        al = (al * m)[..., None]
        for k in ("color", "normal", "orm"):
            old_ = A[k][y0:y1, x0:x1, :3]; a = old_.copy()
            if heal is not None:
                mo, base = heal
                al2 = mo.astype(np.float32)
                for _ in range(2): al2 = (al2 + np.roll(al2, 1, 0) + np.roll(al2, -1, 0) + np.roll(al2, 1, 1) + np.roll(al2, -1, 1)) / 5
                al2 = np.maximum(al2, mo)[..., None] * m[..., None]
                if k == "color":
                    lum_ = old_ @ np.array([.299, .587, .114]); blur_ = lum_.copy()
                    for _ in range(3): blur_ = (blur_ + np.roll(blur_, 1, 0) + np.roll(blur_, -1, 0) + np.roll(blur_, 1, 1) + np.roll(blur_, -1, 1)) / 5
                    hp_ = (lum_ - blur_)[ring & ~mo]; a = base + (rng.choice(hp_, size=old_.shape[:2]) * 0.6)[..., None]
                elif k == "normal": a = np.broadcast_to(np.array([0.5, 0.5, 1.0], np.float32), old_.shape).copy()
                else: continue
                A[k][y0:y1, x0:x1, :3] = old_ * (1 - al2) + a * al2; continue
            if donor is not None:
                a[m] = old_[donor]; A[k][y0:y1, x0:x1, :3] = old_ * (1 - al) + a * al; continue
            if k == "color":
                a[m] = gfill if gfill is not None else a[ring].mean(0)
                if gfill is None:
                    for _ in range(400): nb = (np.roll(a, 1, 0) + np.roll(a, -1, 0) + np.roll(a, 1, 1) + np.roll(a, -1, 1)) / 4; a[m] = nb[m]
                lum = old_ @ np.array([.299, .587, .114]); blur = lum.copy()
                for _ in range(3): blur = (blur + np.roll(blur, 1, 0) + np.roll(blur, -1, 0) + np.roll(blur, 1, 1) + np.roll(blur, -1, 1)) / 5
                hp = (lum - blur)[ring]; a[m] += (rng.choice(hp, size=int(m.sum())) * 0.6 * ic.get("grain", 1.0))[:, None]
            elif k == "normal": a[m] = (0.5, 0.5, 1.0)
            else: a[m] = np.median(old_[ring], 0)
            A[k][y0:y1, x0:x1, :3] = old_ * (1 - al) + a * al
        out["texels"] += int(m.sum()); out["red_left"] += int((redl[y0:y1, x0:x1] & m).sum())
    for k, im in imgs.items(): im.pixels[:] = A[k].ravel(); im.pack()
    return out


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
    thr = mc.get("thr", 0.5); n = 0; nf = 0; grow = mc.get("grow", 0)
    M = np.zeros((H, W), bool); P = np.zeros((H, W), bool)   # M: fur texels, P: texels of every other face (never touched by the dilation)
    for p in me.polygons:
        su = mc.get("strip_u")
        in_strip = su is not None and np.mean([uvl[li].uv.x for li in p.loop_indices]) > su
        fur = not (fv[list(p.vertices)].mean() < thr and not in_strip and not (zmin is not None and (mw @ p.center).z > zmin))
        px = _face_px(p, uvl, W, H)
        if px is None: continue
        if not fur:
            if grow: P[px[0], px[1]] = True
            continue
        M[px[0], px[1]] = True; nf += 1
    if grow: M = _dil(M, grow) & ~P   # island borders: bilinear sampling bleeds the gutter texels (old metal bake = veins) onto the fur
    O[..., 1] = np.where(M, np.maximum(O[..., 1], mc.get("rough_min", 0.8)), O[..., 1])
    O[..., 2] = np.where(M, np.minimum(O[..., 2], mc.get("metal_max", 0.05)), O[..., 2]); n = int(M.sum())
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


def smooth_verts(obj, weights, it=6, fac=0.5, taubin=False, normal_only=False, mu=-0.53, renormal=False):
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
    gn = np.zeros_like(gpos)
    if normal_only:
        vn = np.empty(n * 3); me.vertex_normals.foreach_get("vector", vn); vn = vn.reshape(-1, 3)
        np.add.at(gn, gid, vn); gn /= np.maximum(np.linalg.norm(gn, axis=1, keepdims=True), 1e-9)
    def step(gpos, f):
        new = gpos.copy()
        for g, nb in adjl.items():
            d = (gpos[nb].mean(0) - gpos[g]) * f * gw[g]
            if normal_only: d = gn[g] * float(d @ gn[g])
            new[g] = gpos[g] + d
        return new
    for _ in range(it):
        gpos = step(gpos, fac)
        if taubin: gpos = step(gpos, mu)   # Taubin lambda|mu: low-pass without shrinking the dome
    aff = np.isin(gid, np.array(list(adjl)))
    co[aff] = gpos[gid[aff]]
    me.vertices.foreach_set("co", co.ravel()); me.update()
    if renormal and me.has_custom_normals:   # the GLB carries baked per-corner normals: re-derive them from the relaxed surface (weighted blend)
        nl = len(me.loops); lv = np.empty(nl, np.int64); me.loops.foreach_get("vertex_index", lv)
        npoly = len(me.polygons); ls = np.empty(npoly, np.int64); lt = np.empty(npoly, np.int64); pa = np.empty(npoly); pn = np.empty(npoly * 3)
        me.polygons.foreach_get("loop_start", ls); me.polygons.foreach_get("loop_total", lt); me.polygons.foreach_get("area", pa); me.polygons.foreach_get("normal", pn); pn = pn.reshape(-1, 3)
        lp = np.repeat(np.arange(npoly), lt)
        gnrm = np.zeros((gid.max() + 1, 3)); np.add.at(gnrm, gid[lv], pn[lp] * pa[lp][:, None]); gnrm /= np.maximum(np.linalg.norm(gnrm, axis=1, keepdims=True), 1e-9)
        cn = np.empty(nl * 3); me.corner_normals.foreach_get("vector", cn); cn = cn.reshape(-1, 3)
        wl = np.zeros(gid.max() + 1); 
        for g, w in gw.items(): wl[g] = min(1.0, 1.5 * w)
        wv = wl[gid[lv]][:, None]; nn = cn * (1 - wv) + gnrm[gid[lv]] * wv; nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
        me.normals_split_custom_set([tuple(x) for x in nn])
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



def cover_plate(obj, arm, cfg):
    """Overlay armour plate that sits on the shoulder (shrinkwrap + offset, solidify, bevel).
    cfg: centre, size [width, height] metres (local u,v), y_min (do not overlap the kept X),
    offset, thickness, bevel, subdiv, color (optional RGB), metal, rough."""
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    import bmesh
    arm.data.pose_position = "REST"; bpy.context.view_layer.update()
    mw = obj.matrix_world; imw = mw.inverted(); me = obj.data
    cen = Vector(cfg["centre"]); sx, sy = cfg.get("size", [0.10, 0.12]); sx, sy = sx / 2, sy / 2
    off = float(cfg.get("offset", 0.003)); thick = float(cfg.get("thickness", 0.004))
    y_min = float(cfg.get("y_min", -9)); nu = nv = int(cfg.get("subdiv", 20))
    cr = float(cfg.get("corner", 0.28)) * min(sx, sy)
    # area-weighted normal of nearby faces, flipped to point away from the body origin
    acc = Vector((0, 0, 0)); wsum = 0.0
    for p in me.polygons:
        c = mw @ p.center
        if (c - cen).length > 0.05: continue
        n = (mw.to_3x3() @ p.normal).normalized(); a = max(p.area, 1e-8)
        acc += n * a; wsum += a
    n = (acc / max(wsum, 1e-8)).normalized()
    com = Vector(sum((mw @ v.co for v in me.vertices), Vector()) / len(me.vertices))
    if n.dot(cen - com) < 0: n = -n
    up = Vector((0, 0, 1)); u = n.cross(up)
    if u.length < 0.2: u = n.cross(Vector((0, 1, 0)))
    u.normalize(); v = u.cross(n).normalized()
    # rounded-rectangle grid in the tangent plane, front edge clamped at y_min
    grid = []
    for i in range(nv):
        for j in range(nu):
            px = (-1 + 2 * j / (nu - 1)) * sx; py = (-1 + 2 * i / (nv - 1)) * sy
            if abs(px) > sx - cr and abs(py) > sy - cr:
                cx, cy = (sx - cr) * (1 if px > 0 else -1), (sy - cr) * (1 if py > 0 else -1)
                dx, dy = px - cx, py - cy; L = (dx * dx + dy * dy) ** 0.5
                if L > cr: px, py = cx + dx / L * cr, cy + dy / L * cr
            wco = cen + u * px + v * py
            if wco.y < y_min and abs(u.y) > 1e-6:
                px = (y_min - cen.y - v.y * py) / u.y; wco = cen + u * px + v * py
            grid.append(wco)
    faces = []
    for i in range(nv - 1):
        for j in range(nu - 1):
            a = i * nu + j; b = a + 1; c = a + nu; d = c + 1
            # skip slivers from the y_min clamp
            pa, pb, pc, pd = grid[a], grid[b], grid[c], grid[d]
            if (pb - pa).length < 1e-5 or (pd - pc).length < 1e-5: continue
            faces.append((a, b, d, c))
    pme = bpy.data.meshes.new("cover_plate")
    pme.from_pydata([tuple(imw @ co) for co in grid], [], faces); pme.update()
    pme.uv_layers.new(name="UVMap")
    uv = pme.uv_layers.active.data
    for pi, f in enumerate(pme.polygons):
        for li in f.loop_indices:
            vi = pme.loops[li].vertex_index; j = vi % nu; i = vi // nu
            uv[li].uv = (j / (nu - 1), i / (nv - 1))
    plate = bpy.data.objects.new(cfg.get("name", "cover_plate"), pme)
    bpy.context.scene.collection.objects.link(plate)
    plate.matrix_world = mw.copy()
    # shrinkwrap onto the shoulder, then solidify and bevel (parented after weights)
    sw = plate.modifiers.new("sw", "SHRINKWRAP")
    sw.target = obj; sw.wrap_method = "NEAREST_SURFACEPOINT"; sw.offset = off; sw.wrap_mode = "ABOVE_SURFACE"
    _apply(plate, sw.name)
    so = plate.modifiers.new("so", "SOLIDIFY")
    so.thickness = thick; so.offset = 1.0; so.use_even_offset = True; so.use_quality_normals = True
    so.use_rim = True; so.use_rim_only = False
    _apply(plate, so.name)
    bv = plate.modifiers.new("bv", "BEVEL")
    bv.width = float(cfg.get("bevel", 0.0012)); bv.segments = int(cfg.get("bevel_seg", 2)); bv.limit_method = "ANGLE"; bv.angle_limit = 1.15
    _apply(plate, bv.name)
    bpy.context.view_layer.objects.active = plate; plate.select_set(True)
    bpy.ops.object.shade_smooth()
    _transfer_weights(plate, obj)
    # parent like the body, preserving world pose, then armature modifier
    keep = plate.matrix_world.copy()
    plate.parent = obj.parent; plate.parent_type = obj.parent_type
    if plate.parent is not None:
        plate.matrix_parent_inverse = plate.parent.matrix_world.inverted() @ keep
    plate.matrix_world = keep
    am = plate.modifiers.new("arm", "ARMATURE"); am.object = arm; am.use_vertex_groups = True
    # PBR material matched to neighbouring armour, with rivets + panel lines in a small baked map
    col = cfg.get("color") or _sample_armour_color(obj, cen, 0.12, 0.05)
    mat = _plate_material(cfg.get("name", "cover_plate"), col, cfg.get("metal", 0.62), cfg.get("rough", 0.38))
    pme.materials.append(mat)
    # report
    accw = {}
    for v in plate.data.vertices:
        for ge in v.groups: accw[plate.vertex_groups[ge.group].name] = accw.get(plate.vertex_groups[ge.group].name, 0) + ge.weight
    s = sum(accw.values()) or 1
    top = {k: round(v / s, 3) for k, v in sorted(accw.items(), key=lambda t: -t[1])[:6]}
    arm.data.pose_position = "POSE"
    return {"name": plate.name, "verts": len(pme.vertices), "tris": sum(len(p.vertices) - 2 for p in pme.polygons),
            "normal": [round(x, 3) for x in n], "color": [round(float(x), 3) for x in col], "weights": top}


def _apply(o, name):
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier=name)


def _transfer_weights(plate, src):
    from mathutils.bvhtree import BVHTree
    import bmesh
    sm, pm = src.data, plate.data
    for g in src.vertex_groups:
        if plate.vertex_groups.get(g.name) is None: plate.vertex_groups.new(name=g.name)
    bm = bmesh.new(); bm.from_mesh(sm); bm.faces.ensure_lookup_table(); bm.verts.ensure_lookup_table()
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.faces.ensure_lookup_table()
    tree = BVHTree.FromBMesh(bm)
    vg_of = [{ge.group: ge.weight for ge in v.groups} for v in sm.vertices]
    buckets = {g.index: [] for g in plate.vertex_groups}
    # map source group index -> plate group index (same names)
    sm_to_pl = {g.index: plate.vertex_groups[g.name].index for g in src.vertex_groups}
    miss = 0
    pimw = plate.matrix_world; simw = src.matrix_world.inverted()
    for v in pm.vertices:
        hit = tree.find_nearest(simw @ (pimw @ v.co))
        if hit[0] is None: miss += 1; continue
        _loc, _n, fi, _d = hit
        f = bm.faces[fi]
        vs = list(f.verts)
        if len(vs) < 3: continue
        w = _bary(v.co, vs[0].co, vs[1].co, vs[2].co)
        acc = {}
        for wi, vid in zip(w, (vs[0].index, vs[1].index, vs[2].index)):
            for gi, wt in vg_of[vid].items(): acc[gi] = acc.get(gi, 0.0) + wi * wt
        for gi, wt in acc.items():
            if wt > 1e-4: buckets[sm_to_pl[gi]].append((v.index, min(1.0, float(wt))))
    for gi, pairs in buckets.items():
        name = plate.vertex_groups[gi].name
        if pairs: plate.vertex_groups[name].add([i for i, _ in pairs], 0.0, "REPLACE")
        for i, w in pairs: plate.vertex_groups[name].add([i], w, "REPLACE")
    bm.free()
    return miss


def _bary(p, a, b, c):
    from mathutils import Vector
    v0, v1, v2 = b - a, c - a, p - a
    d00, d01, d11 = v0.dot(v0), v0.dot(v1), v1.dot(v1)
    d20, d21 = v2.dot(v0), v2.dot(v1)
    den = d00 * d11 - d01 * d01
    if abs(den) < 1e-16: return (1.0, 0.0, 0.0)
    v = (d11 * d20 - d01 * d21) / den; w = (d00 * d21 - d01 * d20) / den; u = 1 - v - w
    # clamp to triangle
    if u < 0 and v < 0: return (0, 0, 1) if w > 0 else (1, 0, 0)
    if u < 0: return (0, 1 - max(0, min(1, w)), max(0, min(1, w)))  # rough
    return (max(0.0, u), max(0.0, v), max(0.0, w))


def _sample_armour_color(obj, cen, r, hole):
    img = next((i for i in bpy.data.images if i.name.lower().startswith("color") and i.size[0] >= 1024), None)
    if img is None: return [0.73, 0.74, 0.76]
    W, H = img.size; C = np.array(img.pixels[:], np.float32).reshape(H, W, 4)
    me, uvl, mw = obj.data, obj.data.uv_layers.active.data, obj.matrix_world
    cols = []
    for p in me.polygons:
        c = mw @ p.center; d = (c - cen).length
        if d > r or d < hole: continue
        px = _face_px(p, uvl, W, H)
        if px is None: continue
        rgb = C[px[0], px[1], :3]
        lum = rgb @ np.array([0.299, 0.587, 0.114])
        keep = (lum > 0.25) & (lum < 0.85) & (rgb[:, 0] < 1.15 * rgb[:, 1])
        if keep.any(): cols.append(rgb[keep])
    if not cols: return [0.73, 0.74, 0.76]
    return np.median(np.concatenate(cols), 0).tolist()


def _plate_material(name, col, metal, rough):
    """Small unique PBR maps: plate colour, recessed panel frame + rivets, matching metal/rough."""
    res = 512
    C = np.zeros((res, res, 4), np.float32); N = np.zeros_like(C); O = np.zeros_like(C)
    C[..., :3] = col; C[..., 3] = 1
    N[..., 0] = 0.5; N[..., 1] = 0.5; N[..., 2] = 1; N[..., 3] = 1
    O[..., 0] = 1; O[..., 1] = rough; O[..., 2] = metal; O[..., 3] = 1
    yy, xx = np.mgrid[0:res, 0:res]
    u, v = xx / (res - 1), yy / (res - 1)
    # inset frame (panel line ~2.5 mm visually)
    m = 0.08; line = 0.018
    fx = np.minimum(u - m, 1 - m - u); fy = np.minimum(v - m, 1 - m - v)
    frame = (np.minimum(fx, fy) < line) & (np.minimum(fx, fy) > 0) & (u > m - line) & (u < 1 - m + line) & (v > m - m * 0 + m - line)
    frame = ((np.abs(fx) < line) | (np.abs(fy) < line)) & (u >= m - line) & (u <= 1 - m + line) & (v >= m - line) & (v <= 1 - m + line) & ((fx >= -line) & (fy >= -line))
    # cleaner: distance to the inset rectangle border
    def rect_dist(u, v, x0, y0, x1, y1):
        dx = np.maximum(x0 - u, u - x1); dy = np.maximum(y0 - v, v - y1)
        # outside both? use corner euclid; else the inside-or-edge 1d distance
        out = (dx > 0) & (dy > 0)
        d = np.where(out, np.hypot(dx, dy), np.maximum(dx, dy))  # negative inside
        # we want |distance to the outline|, so:
        # for points, distance to border = abs of the in-rect sdf if inside or the out dist
        return np.where((u >= x0) & (u <= x1) & (v >= y0) & (v <= y1),
                        np.minimum(np.minimum(u - x0, x1 - u), np.minimum(v - y0, y1 - v)),
                        np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)))
    dframe = rect_dist(u, v, m, m, 1 - m, 1 - m)
    # "inside distance to border": small positive near the inner side only looks recessed if we also mark a band
    # Use signed sdf of the frame band: |d_border| < line/2, only inside the outer rect
    inside = (u > m * 0.4) & (u < 1 - m * 0.4) & (v > m * 0.4) & (v < 1 - m * 0.4)
    band = inside & (dframe < line)
    # one horizontal panel split through the middle (does not form a letter/sign)
    dsplit = np.abs(v - 0.5)
    split = (dsplit < line * 0.7) & (u > m) & (u < 1 - m)
    groove = band | split
    C[groove, :3] *= 0.82
    O[groove, 0] = 0.7; O[groove, 1] = min(0.95, rough + 0.15)
    # groove normal: tilt toward the outside of the band
    # dframe decreases toward the border from inside; gradient -> inward/outward
    gy, gx = np.gradient(dframe)
    gn = np.hypot(gx, gy) + 1e-6
    nx, ny = 0.5 + 0.35 * gx / gn, 0.5 + 0.35 * gy / gn
    N[groove, 0] = nx[groove]; N[groove, 1] = ny[groove]; N[groove, 2] = 0.85
    # rivets at the four inset corners + mid long edges
    rivets = [(m + 0.04, m + 0.04), (1 - m - 0.04, m + 0.04), (m + 0.04, 1 - m - 0.04), (1 - m - 0.04, 1 - m - 0.04),
              (0.5, m + 0.04), (0.5, 1 - m - 0.04)]
    rr = 0.028; hole = 0.011
    for ru, rv in rivets:
        d = np.hypot(u - ru, v - rv)
        ring = (d <= rr) & (d >= hole)
        cap = d < hole
        C[ring, :3] *= 0.7; C[cap, :3] = np.clip(np.array(col) * 1.05, 0, 1)
        O[ring, 1] = min(0.9, rough + 0.1); O[cap, 2] = min(0.85, metal + 0.1)
        angx, angy = (u - ru) / (d + 1e-6), (v - rv) / (d + 1e-6)
        N[ring, 0] = 0.5 + 0.4 * angx[ring]; N[ring, 1] = 0.5 + 0.4 * angy[ring]; N[ring, 2] = 0.8
        N[cap, 0] = 0.5; N[cap, 1] = 0.5; N[cap, 2] = 1.0
        O[d <= rr, 0] = np.minimum(O[d <= rr, 0], 0.85)
    def pack(tag, arr, cs="sRGB" if False else "Non-Color"):
        im = bpy.data.images.new(name + "_" + tag, res, res, alpha=True)
        im.pixels[:] = arr.ravel(); im.pack()
        return im
    imC = bpy.data.images.new(name + "_Color", res, res, alpha=True); imC.colorspace_settings.name = "sRGB"; imC.pixels[:] = C.ravel(); imC.pack()
    imN = bpy.data.images.new(name + "_Normal", res, res, alpha=True); imN.colorspace_settings.name = "Non-Color"; imN.pixels[:] = N.ravel(); imN.pack()
    imO = bpy.data.images.new(name + "_ORM", res, res, alpha=True); imO.colorspace_settings.name = "Non-Color"; imO.pixels[:] = O.ravel(); imO.pack()
    mat = bpy.data.materials.new(name); mat.use_nodes = True; nt = mat.node_tree
    pb = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    def tex(im, loc):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = im; t.location = loc; return t
    tC, tN, tO = tex(imC, (-500, 200)), tex(imN, (-500, -200)), tex(imO, (-500, 0))
    tN.image.colorspace_settings.name = "Non-Color"; tO.image.colorspace_settings.name = "Non-Color"
    sep = nt.nodes.new("ShaderNodeSeparateColor"); sep.location = (-220, 0)
    nrm = nt.nodes.new("ShaderNodeNormalMap"); nrm.location = (-220, -220); nrm.space = "TANGENT"
    nt.links.new(tC.outputs["Color"], pb.inputs["Base Color"])
    nt.links.new(tO.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], pb.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], pb.inputs["Metallic"])
    nt.links.new(tN.outputs["Color"], nrm.inputs["Color"]); nt.links.new(nrm.outputs["Normal"], pb.inputs["Normal"])
    if "Specular IOR Level" in pb.inputs: pb.inputs["Specular IOR Level"].default_value = 0.5
    return mat
