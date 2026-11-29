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
            return (du / (a * scale)) ** 2 + (dv / (b * scale)) ** 2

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
            th = math.atan2(dv / b, du / a)
            bb = bu if math.sin(th) > 0 else bl
            # almond: sharpen corners slightly
            cu = a * math.cos(th); cv = bb * math.sin(th) * (1 - 0.18 * math.cos(th) ** 2)
            newp = c + u * cu + v * cv + n * dn
            vv.co = mwi @ newp
            rim.append((cu, cv, dn)); rim_v.append(vv)
        insides.append(inside)
        # 3) eyeball: ellipsoid, push back until every rim point is >= 1 mm in front of it
        Ruv, Rn = a * 1.18, a * cfg.get("depth_ratio", 0.9)   # deep enough to fill the opening from the side
        k = 0.0
        for (cu, cv, dn) in rim:
            r = min(1.0, math.hypot(cu, cv) / Ruv)
            surf = Rn * math.sqrt(max(0.0, 1 - r * r))   # eyeball surface offset relative to its centre
            k = max(k, surf - dn + 0.001)
        for vv in bm.verts:                               # never poke through the surrounding lids/brow
            p = mw @ vv.co
            if inside(p, 1.35) >= 1.0: continue
            du, dv, dn = local(p)
            r = math.hypot(du, dv) / Ruv
            if r >= 1.0: continue
            k = max(k, Rn * math.sqrt(1 - r * r) - dn + 0.0005)
        centre = c - n * k
        # 3b) socket: extrude the lid rim inwards down onto the eyeball so oblique/profile views never see
        #     through the opening into the (empty) head shell
        rim_set = set(rim_v)
        redges = [e for e in bm.edges if e.is_boundary and e.verts[0] in rim_set and e.verts[1] in rim_set]
        if redges:
            ext = bmesh.ops.extrude_edge_only(bm, edges=redges)
            for nv in [g for g in ext["geom"] if isinstance(g, bmesh.types.BMVert)]:
                p = mw @ nv.co; du, dv, dn = local(p)
                r = min(0.98, math.hypot(du, dv) / Ruv)
                target = -k + Rn * math.sqrt(1 - r * r) - 0.0015
                q = c + u * du * 0.92 + v * dv * 0.92 + n * target
                nv.co = mwi @ q
            for f in [g for g in ext["geom"] if isinstance(g, bmesh.types.BMFace)]:
                fc = mw @ f.calc_center_median(); axis = c + n * (fc - c).dot(n)
                if (mw.to_3x3() @ f.normal).dot(axis - fc) < 0:
                    f.normal_flip()
            bm.normal_update()
        bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=1.0)
        eye = bpy.context.active_object; eye.name = f"eye_{'L' if side < 0 else 'R'}"
        bpy.ops.object.shade_smooth()
        R = Matrix((u, v, n)).transposed().to_4x4()   # local X=u, Y=v, Z=n (pupil at +Z pole)
        eye.matrix_world = Matrix.Translation(centre) @ R @ Matrix.Diagonal((Ruv, Ruv, Rn, 1.0))
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
        if eye_mat is None:
            eye_mat = _eye_material("eye_wolf_amber", _eye_texture("eye_wolf_amber_tex", cfg.get("iris", [0.85, 0.52, 0.10])))
        eye.data.materials.append(eye_mat)
        vg = eye.vertex_groups.new(name=head_bone); vg.add(list(range(len(eye.data.vertices))), 1.0, "REPLACE")
        mod = eye.modifiers.new("Armature", "ARMATURE"); mod.object = arm
        mw_eye = eye.matrix_world.copy(); eye.parent = arm; eye.matrix_world = mw_eye
        report.append({"eye": eye.name, "surface": [round(x, 4) for x in c], "depth_k": round(k, 4), "rim_verts": len(rim)})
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
