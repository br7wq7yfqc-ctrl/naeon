"""Animation fixes for rigged heroes (Blender). lean_fix: {"run": {"mixamorig:Spine": -8, ...}} rotates the listed
bones about the WORLD lateral axis (X; hero faces -Y) by the given degrees on every frame (pivot = bone head),
parents first, children inherit. Negative = more upright. Rewrites the action with one key per frame."""
import bpy, math
from mathutils import Matrix, Vector


def _fcurves(a):
    out = list(getattr(a, "fcurves", []) or [])
    if not out and hasattr(a, "layers"):
        for l in a.layers:
            for st in l.strips:
                for cb in st.channelbags: out += list(cb.fcurves)
    return out


def torso_lean(arm, action_name):
    sc = bpy.context.scene; act = bpy.data.actions[action_name]
    ad = arm.animation_data or arm.animation_data_create(); prev = ad.action; ad.action = act
    f0, f1 = map(int, act.frame_range); vals = []
    for f in range(f0, f1 + 1):
        sc.frame_set(f)
        d = (arm.matrix_world @ arm.pose.bones["mixamorig:Neck"].head) - (arm.matrix_world @ arm.pose.bones["mixamorig:Hips"].head)
        vals.append(math.degrees(math.atan2(-d.y, d.z)))
    ad.action = prev
    return round(sum(vals) / len(vals), 1)


def lean_fix(arm, cfg):
    sc = bpy.context.scene; rep = {}
    arm.data.pose_position = "POSE"
    ad = arm.animation_data or arm.animation_data_create(); prev = ad.action
    order = [b.name for b in arm.pose.bones]   # parents come before children
    for an, bones in cfg.items():
        act = bpy.data.actions.get(an)
        if act is None: continue
        before = torso_lean(arm, an)
        ad.action = act
        names = sorted(bones, key=order.index)
        f0, f1 = map(int, act.frame_range)
        res = {n: [] for n in names}
        for f in range(f0, f1 + 1):
            sc.frame_set(f)
            for n in names:
                pb = arm.pose.bones[n]
                mw = arm.matrix_world @ pb.matrix
                hw = arm.matrix_world @ pb.head
                R = Matrix.Translation(hw) @ Matrix.Rotation(math.radians(bones[n]), 4, "X") @ Matrix.Translation(-hw)
                pb.matrix = arm.matrix_world.inverted() @ R @ mw
                bpy.context.view_layer.update()
                res[n].append((f, pb.rotation_quaternion.copy()))
        for n in names:
            dp = f'pose.bones["{n}"].rotation_quaternion'
            for fc in [c for c in _fcurves(act) if c.data_path == dp]:
                kp = fc.keyframe_points
                while len(kp): kp.remove(kp[0], fast=True)
                kp.add(len(res[n]))
                for i, (f, q) in enumerate(res[n]):
                    kp[i].co = (f, q[fc.array_index]); kp[i].interpolation = "LINEAR"
                fc.update()
        rep[an] = {"torso_lean_deg_before": before, "torso_lean_deg_after": torso_lean(arm, an)}
    ad.action = prev
    return rep
