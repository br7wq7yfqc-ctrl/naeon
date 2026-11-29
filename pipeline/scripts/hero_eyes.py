"""Open eyelids + real 3D eyeballs for Tripo heroes (Blender, used by hero_rigged_process.py).

cfg (JSON): {"eyes": [[x, z], ...] world coords (m) of eye centres seen from the front (-Y),
             "a": half width, "b_up": upper half height, "b_low": lower half height (m),
             "tilt_deg": outer-corner-up tilt, "iris": [r,g,b], "rim_dark": 0.05}
Steps per eye: raycast face surface, cut an almond opening, snap the lid boundary to a clean almond curve,
paint a dark lid margin into the base-colour texture, add an ellipsoid eyeball (pupil/iris/limbal ring texture,
low roughness + clearcoat) skinned 100% to the head bone, placed behind the lid rim.
Returns the set of mesh vertex indices on/near the lids (to protect from decimation).
"""
import bpy, bmesh, math
import numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree


def _eye_texture(name, iris, size=512):
    img = bpy.data.images.new(name, size, size, alpha=False)
    v = (np.arange(size) + 0.5) / size
    u = (np.arange(size) + 0.5) / size
    U, V = np.meshgrid(u, v)
    phi = (1.0 - V) * 180.0                      # degrees from the front pole (UV sphere top = +Z)
    rng = np.random.default_rng(7)
    streak = np.interp(U * 96 % 96, np.arange(97), rng.random(97)) * 0.25 + 0.875
    iris = np.array(iris)
    inner = iris * 1.25; outer = iris * 0.55
    t = np.clip((phi - 10) / (55 - 10), 0, 1)[..., None] ** 0.8
    col = inner * (1 - t) + outer * t
    col = col * streak[..., None]
    limbal = np.clip((phi - 50) / 6, 0, 1)[..., None]
    col = col * (1 - 0.75 * limbal)
    sclera = np.array([0.20, 0.14, 0.09])
    col = np.where((phi > 56)[..., None], sclera, col)
    pupil = np.clip((phi - 9.5) / 2.0, 0, 1)[..., None]
    col = col * pupil + np.array([0.008, 0.006, 0.005]) * (1 - pupil)
    col = np.clip(col, 0, 1)
    px = np.concatenate([col, np.ones((size, size, 1))], axis=2).astype(np.float32)
    img.pixels[:] = px.ravel()
    img.pack()
    return img


def _eye_material(name, img):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage"); tex.image = img
    nt.links.new(tex.outputs["Color"], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.08
    b.inputs["Metallic"].default_value = 0.0
    for k, v in (("Coat Weight", 1.0), ("Coat Roughness", 0.02), ("Specular IOR Level", 0.6)):
        if k in b.inputs: b.inputs[k].default_value = v
    return m


def add_eyes(obj, arm, cfg, head_bone="mixamorig:Head"):
    a, bu, bl = cfg.get("a", 0.0165), cfg.get("b_up", 0.0095), cfg.get("b_low", 0.0075)
    a_out = cfg.get("a_out", a)                      # outer (lateral) half width; > a opens the lateral corner
    yaw_out = math.radians(cfg.get("yaw_out_deg", 0.0))   # eyeball axis turned outward (iris readable in profile)
    bulge = cfg.get("cornea_bulge", 0.0)             # cornea dome height, fraction of the eyeball depth radius
    fwd = cfg.get("forward_m", 0.0)                  # bring the eyeball forward (m)
    near_scale = cfg.get("near_check_scale", 1.6)
    tilt = math.radians(cfg.get("tilt_deg", 20.0))
    rim_dark = cfg.get("rim_dark", 0.04)
    mw = obj.matrix_world.copy(); mwi = mw.inverted()
    bm = bmesh.new(); bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    world = [mw @ v.co for v in bm.verts]
    tris = [[f.verts[i].index for i in range(3)] for f in bm.faces if len(f.verts) == 3]
    bvh = BVHTree.FromPolygons(world, [[v.index for v in f.verts] for f in bm.faces])
    uv_layer = bm.loops.layers.uv.active
    color_img = next((i for i in bpy.data.images if i.name.lower().startswith("color")), None)
    tex = None
    orm_img = next((i for i in bpy.data.images if i.name.lower().startswith("orm")), None)
    orm = None
    if color_img is not None:
        W, H = color_img.size
        tex = np.array(color_img.pixels[:], dtype=np.float32).reshape(H, W, 4)
    if orm_img is not None:
        Wo, Ho = orm_img.size
        orm = np.array(orm_img.pixels[:], dtype=np.float32).reshape(Ho, Wo, 4)
    protect = set(); report = []; insides = []
    eye_mat = None
    for (ex, ez) in cfg["eyes"]:
        hit = bvh.ray_cast(Vector((ex, -1.0, ez)), Vector((0, 1, 0)))
        if hit[0] is None:
            raise RuntimeError(f"eye raycast missed at {ex},{ez}")
        c, n = hit[0], hit[1].normalized()
        if n.y > 0: n = -n
        side = 1.0 if ex > 0 else -1.0
        lat = Vector((side, 0, 0)); lat = (lat - n * lat.dot(n)).normalized()
        up0 = n.cross(lat).normalized()
        if up0.z < 0: up0 = -up0
        # tilt: rotate lateral axis so the OUTER corner goes up
        u = (lat * math.cos(tilt) + up0 * math.sin(tilt)).normalized()
        v = n.cross(u).normalized()
        if v.z < 0: v = -v

        def local(p):
            d = p - c
            return d.dot(u), d.dot(v), d.dot(n)

        def inside(p, scale=1.0, c=c, u=u, v=v, n=n):
            d = p - c; du, dv, dn = d.dot(u), d.dot(v), d.dot(n)
            if dn < -0.02 or dn > 0.02: return 99.0
            b = bu if dv > 0 else bl
            aa = a_out if du > 0 else a
            return (du / (aa * scale)) ** 2 + (dv / (b * scale)) ** 2

        # 0) densify the local mesh so the opening is a smooth almond, not a polygon of big faces
        for _ in range(2):
            loc = [f for f in bm.faces if inside(mw @ f.calc_center_median(), 2.0) < 1.0]
            edges = list({e for f in loc for e in f.edges})
            if edges:
                bmesh.ops.subdivide_edges(bm, edges=edges, cuts=1, use_grid_fill=True)
            bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
        # 1) cut the opening
        kill = [f for f in bm.faces if inside(mw @ f.calc_center_median()) < 1.0]
        bmesh.ops.delete(bm, geom=kill, context="FACES_ONLY")
        loose = [vv for vv in bm.verts if not vv.link_faces]
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
        bm.verts.ensure_lookup_table()
        # 2) snap boundary verts (near this eye) onto the almond curve, keep their depth
        bnd = [vv for vv in bm.verts if vv.is_boundary and inside(mw @ vv.co) < 2.5]
        rim = []; rim_v = []
        for vv in bnd:
            p = mw @ vv.co; du, dv, dn = local(p)
            b = bu if dv > 0 else bl
            aa = a_out if du > 0 else a
            th = math.atan2(dv / b, du / aa)
            bb = bu if math.sin(th) > 0 else bl
            # almond: sharpen corners slightly
            cu = aa * math.cos(th); cv = bb * math.sin(th) * (1 - 0.18 * math.cos(th) ** 2)
            newp = c + u * cu + v * cv + n * dn
            vv.co = mwi @ newp
            rim.append((cu, cv, dn)); rim_v.append(vv)
        insides.append(inside)
        # 3) eyeball: ellipsoid in its own frame (axis n_e turned outward by yaw_out), centred on the opening,
        #    pushed back along n_e until rim/lid points are in front of it
        Ruv, Rn = (a + a_out) * 0.5 * cfg.get("ruv_ratio", 1.18), (a + a_out) * 0.5 * cfg.get("depth_ratio", 0.9)
        c0 = c + u * (a_out - a) * 0.5
        lat_o = u * math.cos(tilt) - v * math.sin(tilt)       # u without the tilt = lateral outward
        n_e = (n * math.cos(yaw_out) + lat_o.normalized() * math.sin(yaw_out)).normalized()
        u_e = (u - n_e * u.dot(n_e)).normalized(); v_e = n_e.cross(u_e).normalized()
        if v_e.dot(v) < 0: v_e = -v_e

        def eframe(p):
            d = p - c0
            return d.dot(u_e), d.dot(v_e), d.dot(n_e)

        def need(p, margin):
            x, y, z = eframe(p)
            r = math.hypot(x, y) / Ruv
            if r >= 1.0: return 0.0
            zc = math.sqrt(1 - r * r)
            return Rn * zc - z + margin
        # depth: lids conform to the eyeball. k = percentile of what each rim point needs; rim points the eyeball
        # would poke through are pushed forward onto it (with a soft falloff to their neighbours)
        needs = sorted(need(mw @ vv.co, 0.0008) for vv in rim_v)
        k = needs[min(len(needs) - 1, int(len(needs) * cfg.get("rim_percentile", 1.0)))] if needs else 0.0
        k_rim_max = needs[-1] if needs else 0.0
        k -= fwd
        # every skin vertex over the eyeball footprint that the ball would poke through is lifted onto it (+0.6 mm);
        # neighbours follow with a smooth falloff -> eyelids drape over the ball, opening keeps its almond shape
        region = [vv for vv in bm.verts if inside(mw @ vv.co, 2.6) < 1.0]
        pushes = []
        for vv in region:
            pw = mw @ vv.co
            d = need(pw, 0.0006) - k
            if d > 0: pushes.append((vv, pw.copy(), d))
        fall = cfg.get("lid_falloff_m", 0.006); moved = 0
        pushed = {id(vv) for vv, _, _ in pushes}
        for vv, pw, d in pushes:
            vv.co = mwi @ (pw + n_e * d); moved += 1
        for vv in region:
            if id(vv) in pushed: continue
            pw = mw @ vv.co; best = 0.0
            for (_, pp, d) in pushes:
                dist = (pw - pp).length
                if dist < fall:
                    t = 1 - dist / fall
                    best = max(best, d * t * t * (3 - 2 * t))
            if best > 0:
                vv.co = mwi @ (pw + n_e * best); moved += 1
        dbg = {"k_rim_max": round(k_rim_max, 4), "k_used": round(k, 4), "lid_verts_moved": moved,
               "max_push_mm": round(max([d for _, _, d in pushes], default=0) * 1000, 1)}
        centre = c0 - n_e * k
        # 3b) socket: extrude the lid rim inwards down onto the eyeball so oblique/profile views never see
        #     through the opening into the (empty) head shell
        rim_set = set(rim_v)
        redges = [e for e in bm.edges if e.is_boundary and e.verts[0] in rim_set and e.verts[1] in rim_set]
        if redges:
            ext = bmesh.ops.extrude_edge_only(bm, edges=redges)
            for nv in [g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)]:
                p = mw @ nv.co; x, y, z = eframe(p)
                r = min(0.98, math.hypot(x, y) / Ruv)
                target = -k + Rn * math.sqrt(1 - r * r) - 0.0015
                q = c0 + u_e * x * 0.92 + v_e * y * 0.92 + n_e * target
                nv.co = mwi @ q
            for f in [g for g in ext["geom"] if isinstance(g, bmesh.types.BMFace)]:
                fc = mw @ f.calc_center_median(); axis = c0 + n_e * (fc - c0).dot(n_e)
                if (mw.to_3x3() @ f.normal).dot(axis - fc) < 0:
                    f.normal_flip()
            bm.normal_update()
        bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=1.0)
        eye = bpy.context.active_object; eye.name = f"eye_{'L' if side < 0 else 'R'}"
        bpy.ops.object.shade_smooth()
        if bulge > 0:   # cornea dome over the iris (front cap, |angle| < ~50 deg)
            c50 = math.cos(math.radians(50))
            for ev in eye.data.vertices:
                z = ev.co.z
                if z > c50:
                    t = (z - c50) / (1 - c50)
                    ev.co.z = z + bulge * t * t
        R = Matrix((u_e, v_e, n_e)).transposed().to_4x4()   # local X=u, Y=v, Z=n (pupil at +Z pole)
        eye.matrix_world = Matrix.Translation(centre) @ R @ Matrix.Diagonal((Ruv, Ruv, Rn, 1.0))
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
        if eye_mat is None:
            eye_mat = _eye_material("eye_wolf_amber", _eye_texture("eye_wolf_amber_tex", cfg.get("iris", [0.85, 0.52, 0.10])))
        eye.data.materials.append(eye_mat)
        vg = eye.vertex_groups.new(name=head_bone); vg.add(list(range(len(eye.data.vertices))), 1.0, "REPLACE")
        mod = eye.modifiers.new("Armature", "ARMATURE"); mod.object = arm
        mw_eye = eye.matrix_world.copy(); eye.parent = arm; eye.matrix_world = mw_eye
        report.append({"eye": eye.name, "surface": [round(x, 4) for x in c], "depth_k": round(k, 4), "rim_verts": len(rim),
                       "yaw_out_deg": round(math.degrees(yaw_out), 1), "bulge": bulge, **dbg})
        # 4) paint a dark lid margin into the base colour (UV raster of faces in the ring)
        if tex is not None and uv_layer is not None:
            for f in bm.faces:
                q = [inside(mw @ l.vert.co) for l in f.loops]
                if min(q) > 3.2: continue
                uvs = [l[uv_layer].uv.copy() for l in f.loops]
                vals = [max(0.0, min(1.0, (math.sqrt(x) - 1.0) / 0.22)) if x < 98 else 1.0 for x in q]
                gvals = [max(0.0, min(1.0, (math.sqrt(x) - 1.0) / 0.75)) if x < 98 else 1.0 for x in q]
                for i in range(1, len(uvs) - 1):
                    tri = (uvs[0], uvs[i], uvs[i + 1])
                    _raster(tex, tri, (gvals[0], gvals[i], gvals[i + 1]), None)
                    if orm is not None:   # matte lids: no metal, rough (kills the cyan env reflections)
                        _raster(orm, tri, (gvals[0], gvals[i], gvals[i + 1]), "orm")
                    _raster(tex, tri, (vals[0], vals[i], vals[i + 1]), rim_dark)
    for vv in bm.verts:
        p = mw @ vv.co
        if any(f(p, 1.6) < 1.0 for f in insides): protect.add(vv.index)
    bm.to_mesh(obj.data); bm.free(); obj.data.update()
    if tex is not None:
        color_img.pixels[:] = tex.ravel(); color_img.pack()
    if orm is not None:
        orm_img.pixels[:] = orm.ravel(); orm_img.pack()
    return protect, report


def _raster(tex, uvs, vals, dark):
    H, W = tex.shape[:2]
    P = [(uv.x % 1.0 * W, uv.y % 1.0 * H) for uv in uvs]
    xs = [p[0] for p in P]; ys = [p[1] for p in P]
    if max(xs) - min(xs) > W * 0.03 or max(ys) - min(ys) > H * 0.03: return   # seams / slivers
    x0, x1 = int(min(xs)) - 1, int(max(xs)) + 2; y0, y1 = int(min(ys)) - 1, int(max(ys)) + 2
    (ax, ay), (bx, by), (cx, cy) = P
    den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
    if abs(den) < 1e-9: return
    for y in range(max(0, y0), min(H, y1)):
        for x in range(max(0, x0), min(W, x1)):
            px, py = x + 0.5, y + 0.5
            w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den
            w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den
            w2 = 1 - w0 - w1
            if min(w0, w1, w2) < -0.02: continue
            t = w0 * vals[0] + w1 * vals[1] + w2 * vals[2]
            if t >= 1.0: continue
            k = 1.0 - t
            if isinstance(dark, str):   # ORM: G=roughness, B=metallic
                c = tex[y, x, :3]
                tex[y, x, 1] = c[1] * (1 - k) + max(c[1], 0.7) * k
                tex[y, x, 2] = c[2] * (1 - k)
            elif dark is None:   # neutralise the old cyan slit tint: desaturate towards fur grey
                c = tex[y, x, :3]; lum = float(c[0] * 0.3 + c[1] * 0.59 + c[2] * 0.11)
                tex[y, x, :3] = c * (1 - k) + np.array([lum * 1.02, lum, lum * 0.97]) * k
            else:
                tex[y, x, :3] = tex[y, x, :3] * (1 - k) + dark * k
