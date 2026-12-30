class_name GraphicsSettings
extends RefCounted

enum AntiAliasingMode {
	OFF = 0,
	FXAA = 1,
	TAA = 2,
	TAA_PLUS_FXAA = 3,
}

enum UpscalingMode {
	NATIVE = 0,
	FSR1 = 1,
	FSR2_QUALITY = 2,
	FSR2_BALANCED = 3,
	FSR2_PERFORMANCE = 4,
}

enum QualityPreset {
	LOW = 0,
	MEDIUM = 1,
	HIGH = 2,
	ULTRA = 3,
}

static func get_preset_name(preset: QualityPreset) -> String:
	match preset:
		QualityPreset.LOW: return "LOW"
		QualityPreset.MEDIUM: return "MEDIUM"
		QualityPreset.HIGH: return "HIGH"
		QualityPreset.ULTRA: return "ULTRA"
	return "HIGH"

static func get_preset_vram_budget_mb(preset: QualityPreset) -> float:
	match preset:
		QualityPreset.LOW: return 2048.0
		QualityPreset.MEDIUM: return 3072.0
		QualityPreset.HIGH: return 4096.0
		QualityPreset.ULTRA: return 6144.0
	return 4096.0

static func apply_preset(
	viewport: Viewport,
	world_env: WorldEnvironment,
	dir_light: DirectionalLight3D,
	preset: QualityPreset,
	max_fps: int = 0,
	vsync_enabled: bool = false
) -> Dictionary:
	var aa_mode := AntiAliasingMode.TAA_PLUS_FXAA
	var upscaling := UpscalingMode.FSR2_QUALITY
	var sharpness := 0.20
	var shadow_size := 4096
	var pos_shadow_size := 4096
	var soft_quality := RenderingServer.SHADOW_QUALITY_SOFT_MEDIUM
	var shadow_dist := 120.0
	var ssao := true
	var ssil := false
	var vol_fog := true
	var glow := true
	var aniso := 4
	var mip_bias := 0.0

	match preset:
		QualityPreset.LOW:
			aa_mode = AntiAliasingMode.FXAA
			upscaling = UpscalingMode.FSR2_PERFORMANCE
			sharpness = 0.45
			shadow_size = 1024
			pos_shadow_size = 1024
			soft_quality = RenderingServer.SHADOW_QUALITY_SOFT_VERY_LOW
			shadow_dist = 60.0
			ssao = false
			ssil = false
			vol_fog = false
			glow = false
			aniso = 1
			mip_bias = 0.5
		QualityPreset.MEDIUM:
			aa_mode = AntiAliasingMode.TAA
			upscaling = UpscalingMode.FSR2_BALANCED
			sharpness = 0.30
			shadow_size = 2048
			pos_shadow_size = 2048
			soft_quality = RenderingServer.SHADOW_QUALITY_SOFT_LOW
			shadow_dist = 90.0
			ssao = true
			ssil = false
			vol_fog = false
			glow = true
			aniso = 2
			mip_bias = 0.25
		QualityPreset.HIGH:
			aa_mode = AntiAliasingMode.TAA_PLUS_FXAA
			upscaling = UpscalingMode.FSR2_QUALITY
			sharpness = 0.20
			shadow_size = 4096
			pos_shadow_size = 4096
			soft_quality = RenderingServer.SHADOW_QUALITY_SOFT_MEDIUM
			shadow_dist = 120.0
			ssao = true
			ssil = false
			vol_fog = true
			glow = true
			aniso = 4
			mip_bias = 0.0
		QualityPreset.ULTRA:
			aa_mode = AntiAliasingMode.TAA_PLUS_FXAA
			upscaling = UpscalingMode.NATIVE
			sharpness = 0.15
			shadow_size = 8192
			pos_shadow_size = 4096
			soft_quality = RenderingServer.SHADOW_QUALITY_SOFT_HIGH
			shadow_dist = 160.0
			ssao = true
			ssil = true
			vol_fog = true
			glow = true
			aniso = 5
			mip_bias = -0.25

	apply_to_viewport(viewport, aa_mode, upscaling, sharpness, max_fps, vsync_enabled, true)

	# Shadow atlas, filtering & positional shadows
	RenderingServer.directional_shadow_atlas_set_size(shadow_size, true)
	RenderingServer.directional_soft_shadow_filter_set_quality(soft_quality)
	RenderingServer.positional_soft_shadow_filter_set_quality(soft_quality)
	viewport.positional_shadow_atlas_size = pos_shadow_size
	if dir_light:
		dir_light.directional_shadow_max_distance = shadow_dist

	# VRAM texture streaming mip bias & anisotropy
	RenderingServer.viewport_set_texture_mipmap_bias(viewport.get_viewport_rid(), mip_bias)
	ProjectSettings.set_setting("rendering/textures/default_filters/anisotropic_filtering_level", aniso)

	# Global illumination & post-processing scalability
	var ssao_q := RenderingServer.ENV_SSAO_QUALITY_HIGH if preset == QualityPreset.ULTRA else (
		RenderingServer.ENV_SSAO_QUALITY_MEDIUM if preset == QualityPreset.HIGH else RenderingServer.ENV_SSAO_QUALITY_LOW
	)
	var ssil_q := RenderingServer.ENV_SSIL_QUALITY_HIGH if preset == QualityPreset.ULTRA else RenderingServer.ENV_SSIL_QUALITY_LOW
	RenderingServer.environment_set_ssao_quality(ssao_q, true, 0.5, 2, 50.0, 300.0)
	RenderingServer.environment_set_ssil_quality(ssil_q, true, 0.5, 4, 50.0, 300.0)

	if world_env and world_env.environment:
		var env := world_env.environment
		env.ssao_enabled = ssao
		env.ssil_enabled = ssil
		env.volumetric_fog_enabled = vol_fog
		env.glow_enabled = glow

	return {
		"preset_name": get_preset_name(preset),
		"vram_budget_mb": get_preset_vram_budget_mb(preset),
		"fsr_mode": upscaling,
		"shadow_size": shadow_size,
	}

static func apply_to_viewport(
	viewport: Viewport,
	aa_mode: AntiAliasingMode = AntiAliasingMode.TAA_PLUS_FXAA,
	upscaling: UpscalingMode = UpscalingMode.FSR2_QUALITY,
	fsr_sharpness: float = 0.2,
	max_fps: int = 0,
	vsync_enabled: bool = false,
	occlusion_culling: bool = true
) -> void:
	match upscaling:
		UpscalingMode.NATIVE:
			viewport.scaling_3d_mode = Viewport.SCALING_3D_MODE_BILINEAR
			viewport.scaling_3d_scale = 1.0
		UpscalingMode.FSR1:
			viewport.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR
			viewport.scaling_3d_scale = 0.77
		UpscalingMode.FSR2_QUALITY:
			viewport.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			viewport.scaling_3d_scale = 0.77
		UpscalingMode.FSR2_BALANCED:
			viewport.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			viewport.scaling_3d_scale = 0.67
		UpscalingMode.FSR2_PERFORMANCE:
			viewport.scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR2
			viewport.scaling_3d_scale = 0.50

	viewport.fsr_sharpness = clampf(fsr_sharpness, 0.0, 2.0)
	viewport.use_occlusion_culling = occlusion_culling

	match aa_mode:
		AntiAliasingMode.OFF:
			viewport.use_taa = false
			viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED
		AntiAliasingMode.FXAA:
			viewport.use_taa = false
			viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_FXAA
		AntiAliasingMode.TAA:
			viewport.use_taa = true
			viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED
		AntiAliasingMode.TAA_PLUS_FXAA:
			viewport.use_taa = true
			viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_FXAA

	Engine.max_fps = max_fps
	DisplayServer.window_set_vsync_mode(
		DisplayServer.VSYNC_ENABLED if vsync_enabled else DisplayServer.VSYNC_DISABLED
	)
