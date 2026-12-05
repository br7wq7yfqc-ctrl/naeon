"""Per-vertex fur mask for the Godot shell-fur shader (hero_fur_shell.gdshader).
Writes a POINT colour attribute "fur": RGB = 1 (albedo unchanged if an importer multiplies vertex colour),
A = fur amount 0..1. Fur = Head (+ Neck where the ORM metal is low), minus dark parts (nose, lips, eye rims)
and the area around the eyes. cfg: {"fur_mask": {"bones": {"Head": 1.0, "Neck": 1.0}, "metal_max": 0.15,
"lum_min": 0.32, "eye_clear_m": 0.024}} (+ "eyes" from the hero cfg)."""
import bpy, numpy as np
from mathutils import Vector


def _img(prefix):
    i = next((i for i in bpy.data.images if i.name.lower().startswith(prefix)), None)
    if i is None: return None
    W, H = i.size
    return np.array(i.pixels[:], dtype=np.float32).reshape(H, W, 4)


def add_fur_mask(obj, cfg):
    fm = cfg.get("fur_mask", {})
    bones = fm.get("bones", {"Head": 1.0, "Neck": 1.0})
    metal_max = fm.get("metal_max", 0.15); lum_min = fm.get("lum_min", 0.32); clear = fm.get("eye_clear_m", 0.024)
    me = obj.data; nv = len(me.vertices)
    C = _img("color"); O = _img("orm")
    uv = me.uv_layers.active.data
    vuv = np.zeros((nv, 2), dtype=np.float32)
    for l in me.loops: vuv[l.vertex_index] = uv[l.index].uv
    H, W = C.shape[:2]
    px = (np.mod(vuv[:, 0], 1.0) * (W - 1)).astype(int); py = (np.mod(vuv[:, 1], 1.0) * (H - 1)).astype(int)
    lum = C[py, px, :3].mean(1)
    metal = O[py, px, 2] if O is not None else np.zeros(nv)
    gidx = {g.index: g.name.split(":")[-1] for g in obj.vertex_groups}
    w = np.zeros(nv, dtype=np.float32)
    for v in me.vertices:
        for g in v.groups:
            b = gidx.get(g.group)
            if b in bones:
                k = bones[b]
                if b != "Head" and metal[v.index] > metal_max: k = 0.0
                w[v.index] += g.weight * k
    w = np.clip(w, 0, 1)
    w *= np.clip((lum - lum_min) / 0.12, 0, 1)
    mw = obj.matrix_world
    eyes = [Vector((x, -0.09, z)) for x, z in cfg.get("eyes", [])]
    if eyes:
        for v in me.vertices:
            if w[v.index] <= 0: continue
            p = mw @ v.co
            d = min((p - e).length for e in eyes)
            if d < clear * 1.6: w[v.index] *= max(0.0, (d - clear) / (clear * 0.6))
    attr = me.color_attributes.get("fur") or me.color_attributes.new("fur", "FLOAT_COLOR", "POINT")
    col = np.ones((nv, 4), dtype=np.float32); col[:, 3] = w
    attr.data.foreach_set("color", col.ravel())
    me.color_attributes.active_color = attr
    try: me.color_attributes.render_color_index = me.color_attributes.active_color_index
    except Exception: pass
    return {"fur_verts": int((w > 0.5).sum()), "fur_mean": round(float(w.mean()), 3)}
