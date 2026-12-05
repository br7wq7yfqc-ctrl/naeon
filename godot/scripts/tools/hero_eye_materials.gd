## Eye material overrides for imported hero GLBs (glTF has no refraction).
## eye_cornea_*  -> additive premultiplied layer: soft highlight, no grazing-angle fringe;
## eye_L / eye_R -> moist (roughness 0.42) iris/sclera; eye_socket_dark -> matte, never furred.
class_name HeroEyeMaterials
extends RefCounted

const CORNEA_ROUGHNESS := 0.2
const CORNEA_CLEARCOAT_ROUGHNESS := 0.22
const EYE_ROUGHNESS := 0.5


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
				e.metallic_specular = 0.18
				mi.set_surface_override_material(s, e)
				n += 1
			elif base and mname.begins_with("eye_socket"):
				var k := base.duplicate() as BaseMaterial3D
				k.roughness = 1.0
				k.metallic = 0.0
				k.metallic_specular = 0.05
				k.vertex_color_use_as_albedo = false
				mi.set_surface_override_material(s, k)
				n += 1
	return n


## Cornea: purely additive premultiplied layer. One soft highlight per light (Blinn-Phong) faded out at
## grazing angles so the dome edge never shows a coloured (cyan rim-light) fringe; tiny view-facing sheen.
const CORNEA_SHADER := """
shader_type spatial;
render_mode blend_premul_alpha, cull_back, depth_draw_never, ambient_light_disabled;
uniform float spec_power = 260.0;
uniform float spec_strength = 1.1;
uniform float edge_lo = 0.25;
uniform float edge_hi = 0.6;
varying float facing;
void fragment() {
	ALBEDO = vec3(0.0);
	ALPHA = 0.0;
	ROUGHNESS = 1.0;
	SPECULAR = 0.0;
	facing = smoothstep(edge_lo, edge_hi, clamp(dot(NORMAL, VIEW), 0.0, 1.0));
	EMISSION = vec3(0.012) * facing;
}
void light() {
	vec3 h = normalize(LIGHT + VIEW);
	float s = pow(max(dot(NORMAL, h), 0.0), spec_power) * spec_strength * facing;
	SPECULAR_LIGHT += s * LIGHT_COLOR * ATTENUATION * mix(vec3(1.0), vec3(1.0, 0.97, 0.92), 0.5);
}
"""


static func cornea_material() -> Material:
	var sh := Shader.new()
	sh.code = CORNEA_SHADER
	var c := ShaderMaterial.new()
	c.resource_name = "eye_cornea_clear"
	c.shader = sh
	c.render_priority = 1
	return c
