"""Erase a duplicated painted decal (Tripo doubled Ursus' red shoulder X into 'XX').
cfg["decal_erase"]: {"min": [x,y,z], "max": [x,y,z], "keep": "front"|"none", "red_ratio": 1.5, "red_min": 0.18}
Rest-pose world box (hero faces -Y). Faces in the box whose texels are red are split into two groups along Y (k-means);
'front' keeps the group with the smaller Y and erases the other. Erased texels (inside those faces' UV triangles,
red only) are replaced by the median non-red colour sampled from the same faces. Returns a report."""
import bpy
import numpy as np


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
    # dilate to neighbouring faces in the box (the X strokes bleed over face borders)
    ev = {v for i in erase_ids for v in me.polygons[i].vertices}
    faces = [p for p in me.polygons if set(p.vertices) & ev]
    samples = []; n = 0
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
        blk = C[sl[0], sl[1], :3]; m = isred(blk) | (blk[..., 0] > 1.2 * blk[..., 1]) & (blk[..., 0] > 0.1)
        blk[m] = fill; C[sl[0], sl[1], :3] = blk; n += int(m.sum())
    img.pixels[:] = C.ravel(); img.pack()
    arm.data.pose_position = "POSE"
    return {"red_faces": len(red), "erased_faces": len(faces), "texels": n, "groups_y": [round(float(c0), 3), round(float(c1), 3)], "fill": [round(float(x), 3) for x in fill]}
