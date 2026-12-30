shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

// Realistic tactical PBR shader with triplanar world-space tiling and micro-normal detail.
uniform vec4 albedo_tint : source_color = vec4(0.45, 0.46, 0.48, 1.0);
uniform sampler2D albedo_texture : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D roughness_texture : hint_roughness_r, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_texture : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D detail_normal_texture : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;

uniform float roughness_scale : hint_range(0.0, 2.0) = 0.85;
uniform float metallic_value : hint_range(0.0, 1.0) = 0.05;
uniform float uv_scale = 0.5;
uniform float detail_scale = 4.0;
uniform float detail_strength : hint_range(0.0, 1.0) = 0.35;

varying vec3 world_pos;
varying vec3 world_normal;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize(mat3(MODEL_MATRIX) * NORMAL);
}

vec3 sample_triplanar(sampler2D tex, vec3 p, vec3 n, float scale) {
	vec3 w = pow(abs(n), vec3(4.0));
	w /= max(w.x + w.y + w.z, 0.0001);
	vec3 tx = texture(tex, p.zy * scale).rgb;
	vec3 ty = texture(tex, p.xz * scale).rgb;
	vec3 tz = texture(tex, p.xy * scale).rgb;
	return tx * w.x + ty * w.y + tz * w.z;
}

void fragment() {
	vec3 alb = sample_triplanar(albedo_texture, world_pos, world_normal, uv_scale);
	vec3 rough_s = sample_triplanar(roughness_texture, world_pos, world_normal, uv_scale);
	vec3 n_base = sample_triplanar(normal_texture, world_pos, world_normal, uv_scale);
	vec3 n_detail = sample_triplanar(detail_normal_texture, world_pos, world_normal, detail_scale);

	ALBEDO = alb * albedo_tint.rgb;
	METALLIC = metallic_value;
	ROUGHNESS = clamp(rough_s.r * roughness_scale, 0.05, 1.0);
	NORMAL_MAP = mix(n_base, n_detail, detail_strength);
	NORMAL_MAP_DEPTH = 1.0;
}
