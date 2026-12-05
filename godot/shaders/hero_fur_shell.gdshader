// NAEON hero shell fur (viewer). One material per shell, chained via next_pass on the hero's base material.
// Fur amount per vertex = COLOR.a (written by pipeline/scripts/hero_fur_mask.py); COLOR.rgb is 1.
shader_type spatial;
render_mode cull_back, depth_draw_opaque, diffuse_burley, specular_schlick_ggx;

uniform sampler2D albedo_tex : source_color, filter_linear_mipmap, repeat_enable;
uniform float shell_h = 0.5;          // this shell's height 0..1
uniform float fur_length = 0.012;     // metres (world)
uniform float density = 1400.0;       // strand cells per UV unit
uniform float thickness = 0.8;        // strand radius at the root (cell units)
uniform float gravity_k = 0.3;
uniform vec4 tint : source_color = vec4(1.0);

varying float v_mask;

float hash(vec2 p) {
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

void vertex() {
	v_mask = COLOR.a;
	float model_scale = length(MODEL_MATRIX[0].xyz);
	float h = shell_h * fur_length * v_mask / max(model_scale, 1e-4);
	vec3 g = normalize((inverse(MODEL_MATRIX) * vec4(0.0, -1.0, 0.0, 0.0)).xyz);
	VERTEX += NORMAL * h + g * h * gravity_k * shell_h;
}

void fragment() {
	if (v_mask < 0.05) {
		discard;
	}
	vec2 cell = UV * density;
	vec2 id = floor(cell);
	vec2 f = fract(cell) - 0.5;
	vec2 jitter = vec2(hash(id + 3.1), hash(id + 7.7)) - 0.5;
	float r = hash(id);
	float len = mix(0.45, 1.0, r) * smoothstep(0.05, 0.6, v_mask);
	float rad = thickness * 0.5 * (1.0 - shell_h / max(len, 0.001));
	if (shell_h > len || length(f - jitter * 0.35) > rad) {
		discard;
	}
	vec3 a = texture(albedo_tex, UV).rgb * tint.rgb;
	ALBEDO = a * mix(0.6, 1.08, shell_h);
	ROUGHNESS = 0.9;
	SPECULAR = 0.25;
}
