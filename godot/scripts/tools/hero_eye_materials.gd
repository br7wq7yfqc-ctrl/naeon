## Eye material overrides for imported hero GLBs (glTF has no refraction).
## eye_cornea_*  -> clear premultiplied-alpha layer with a sharp clear-coat highlight;
## eye_L / eye_R -> moist (roughness 0.42) iris/sclera; eye_socket_dark -> matte, never furred.
class_name HeroEyeMaterials
extends RefCounted

const CORNEA_ROUGHNESS := 0.08
const CORNEA_CLEARCOAT_ROUGHNESS := 0.05
const EYE_ROUGHNESS := 0.42


static func apply(root: Node) -> int:
	var n := 0
	for mi in root.find_children("*", "MeshInstance3D", true, false):
		var m: Mesh = mi.mesh
		if m == null:
			continue
		var nm := String(mi.name).to_lower()
		for s in m.get_surface_count():
			var base := mi.get_active_material(s) as BaseMaterial3D
			var mname := base.resource_name.to_lower() if base else ""
			if nm.contains("eye_cornea") or mname.begins_with("eye_cornea"):
				mi.set_surface_override_material(s, cornea_material())
				n += 1
			elif base and (mname.begins_with("eye_wolf") or nm.begins_with("eye_l") or nm.begins_with("eye_r")):
				var e := base.duplicate() as BaseMaterial3D
				e.roughness = EYE_ROUGHNESS
				e.metallic = 0.0
				e.metallic_specular = 0.35
				mi.set_surface_override_material(s, e)
				n += 1
			elif base and mname.begins_with("eye_socket"):
				var k := base.duplicate() as BaseMaterial3D
				k.roughness = 0.6
				k.metallic = 0.0
				k.vertex_color_use_as_albedo = false
				mi.set_surface_override_material(s, k)
				n += 1
	return n


static func cornea_material() -> StandardMaterial3D:
	var c := StandardMaterial3D.new()
	c.resource_name = "eye_cornea_clear"
	c.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	c.blend_mode = BaseMaterial3D.BLEND_MODE_PREMULT_ALPHA
	c.albedo_color = Color(0, 0, 0, 0)
	c.metallic = 0.0
	c.metallic_specular = 0.6
	c.roughness = CORNEA_ROUGHNESS
	c.clearcoat_enabled = true
	c.clearcoat = 1.0
	c.clearcoat_roughness = CORNEA_CLEARCOAT_ROUGHNESS
	c.cull_mode = BaseMaterial3D.CULL_BACK
	c.render_priority = 1
	return c
