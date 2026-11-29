"""Wing bones for Avian (Tripo biped rig has none). Called from hero_rigged_process.py when cfg has "wings".
cfg["wings"]: {"y_min": 0.08, "x_min": 0.05, "groups": ["LeftArm","RightArm","LeftShoulder","RightShoulder"], "parent": "mixamorig:Spine2"}
- wing vertices = behind the back (world y > y_min, rest pose, character faces -Y), lateral (|x| > x_min) and
  dominantly weighted to arm/shoulder bones (Tripo skins the wings to the arms -> they swung with the arms);
- per side a 3-bone chain wing_{1,2,3}_{L,R} from the wing root to the tip (joints = centroids of distance bands
  measured from the root), parented to Spine2;
- wing vertices are re-weighted 100% to the chain (smooth blend along the wing), arm/shoulder weights removed.
Returns a report dict."""
import bpy, math
import numpy as np
from mathutils import Vector


def add_wings(obj, arm, cfg):
    wc = cfg.get("wings", {})
    y_min = wc.get("y_min", 0.08); x_min = wc.get("x_min", 0.05)
    groups = ["mixamorig:" + g for g in wc.get("groups", ["LeftArm", "RightArm", "LeftShoulder", "RightShoulder"])]
    parent = wc.get("parent", "mixamorig:Spine2")
    arm.data.pose_position = "REST"; bpy.context.view_layer.update()
    mw = obj.matrix_world
    names = {g.index: g.name for g in obj.vertex_groups}
    P = np.array([tuple(mw @ v.co) for v in obj.data.vertices])
    sel = {-1: [], 1: []}
    for v in obj.data.vertices:
        p = P[v.index]
        if p[1] <= y_min or abs(p[0]) <= x_min or not v.groups: continue
        dom = max(v.groups, key=lambda g: g.weight)
        if names.get(dom.group) in groups:
            sel[1 if p[0] > 0 else -1].append(v.index)
    awi = arm.matrix_world.inverted()
    rep = {}
    chains = {}
    for s, idx in sel.items():
        if len(idx) < 200: rep[s] = len(idx); continue
        Q = P[idx]
        ax = np.abs(Q[:, 0])
        root = Q[ax < np.quantile(ax, 0.03)].mean(0)
        d = np.linalg.norm(Q - root, axis=1); dmax = np.quantile(d, 0.98)
        joints = [root] + [Q[(d > dmax * (k - 0.08)) & (d < dmax * (k + 0.08))].mean(0) for k in (0.36, 0.7)] + [Q[d > dmax * 0.9].mean(0)]
        chains[s] = (idx, d / dmax, joints)
        rep[s] = len(idx)
    if not chains: return {"wing_verts": rep, "bones": 0}
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm.data.edit_bones; par = eb[parent]
    bone_names = {}
    for s, (idx, t, J) in chains.items():
        side = "R" if s > 0 else "L"   # +X = character's left? Mixamo: LeftArm at +X here -> use L for +X
        side = "L" if s > 0 else "R"
        prev = par; bn = []
        for k in range(3):
            b = eb.new(f"wing_{k + 1}_{side}")
            b.head = awi @ Vector(J[k]); b.tail = awi @ Vector(J[k + 1])
            b.parent = prev; b.use_connect = k > 0
            prev = b; bn.append(b.name)
        bone_names[s] = bn
    bpy.ops.object.mode_set(mode="OBJECT")
    for s, (idx, t, J) in chains.items():
        bn = bone_names[s]
        vgs = [obj.vertex_groups.get(n) or obj.vertex_groups.new(name=n) for n in bn]
        for vi, tt in zip(idx, t):
            v = obj.data.vertices[vi]
            for g in list(v.groups):
                obj.vertex_groups[g.group].remove([vi])
            # piecewise-linear blend: bone k covers t in [k/3, (k+1)/3] with soft overlap
            ws = []
            for k in range(3):
                c = (k + 0.5) / 3; ws.append(max(0.0, 1.0 - abs(tt - c) * 3.0 / 1.5))
            if tt < 1 / 6: ws = [1.0, 0, 0]
            sw = sum(ws) or 1.0
            for k in range(3):
                if ws[k] > 1e-3: vgs[k].add([vi], ws[k] / sw, "REPLACE")
    arm.data.pose_position = "POSE"
    return {"wing_verts": rep, "bones": sum(len(b) for b in bone_names.values()),
            "joints": {("L" if s > 0 else "R"): [[round(float(x), 3) for x in j] for j in c[2]] for s, c in chains.items()}}
