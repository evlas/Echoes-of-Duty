shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

// Optional single-pass viewmodel shader for Godot 4.8 Forward+ (Reverse-Z depth).
// Remaps projection FOV (65-75 deg) independently from World FOV (90-105 deg)
// and compresses NDC depth into the foreground band [1.0 - depth_band, 1.0].
uniform vec4 albedo_color : source_color = vec4(0.18, 0.19, 0.21, 1.0);
uniform float metallic_value : hint_range(0.0, 1.0) = 0.72;
uniform float roughness_value : hint_range(0.0, 1.0) = 0.36;
uniform float viewmodel_fov : hint_range(50.0, 80.0) = 70.0;
uniform float depth_band : hint_range(0.01, 0.25) = 0.06;

void vertex() {
	float aspect = VIEWPORT_SIZE.x / max(VIEWPORT_SIZE.y, 1.0);
	float f = 1.0 / tan(radians(viewmodel_fov) * 0.5);
	float near_p = 0.02;
	float far_p = 10.0;

	vec4 view_pos = MODELVIEW_MATRIX * vec4(VERTEX, 1.0);
	float w = max(-view_pos.z, 0.0001);

	vec4 clip;
	clip.x = view_pos.x * (f / aspect);
	clip.y = view_pos.y * f;
	clip.w = w;

	// Godot 4.8 Forward+ Reverse-Z: near plane maps to 1.0, far plane maps to 0.0.
	float rev_z = near_p / (far_p - near_p) * (far_p / w - 1.0);
	float ndc_foreground = mix(1.0 - depth_band, 1.0, clamp(rev_z, 0.0, 1.0));
	clip.z = ndc_foreground * w;

	POSITION = clip;
}

void fragment() {
	ALBEDO = albedo_color.rgb;
	METALLIC = metallic_value;
	ROUGHNESS = roughness_value;
}
