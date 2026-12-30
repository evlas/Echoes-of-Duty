#include "positional_audio_math.hpp"

#include <algorithm>
#include <cmath>

namespace eod::client {

namespace {

inline float lerp_f(float a, float b, float t) noexcept {
    return a + (b - a) * t;
}

inline float material_occlusion_per_m(SurfaceMaterial mat) noexcept {
    switch (mat) {
        case SurfaceMaterial::Wood:
            return 1.35f;
        case SurfaceMaterial::SheetMetal:
            return 2.65f;
        case SurfaceMaterial::Concrete:
            return 4.50f;
        case SurfaceMaterial::Flesh:
            return 0.85f;
        case SurfaceMaterial::Default:
        default:
            return 2.40f;
    }
}

inline float material_db_loss_per_m(SurfaceMaterial mat) noexcept {
    switch (mat) {
        case SurfaceMaterial::Wood:
            return 14.0f;
        case SurfaceMaterial::SheetMetal:
            return 28.0f;
        case SurfaceMaterial::Concrete:
            return 46.0f;
        case SurfaceMaterial::Flesh:
            return 8.0f;
        case SurfaceMaterial::Default:
        default:
            return 24.0f;
    }
}

} // namespace

AcousticEnvironmentParams compute_acoustic_environment(
    const AcousticRaySample* rays,
    std::size_t count
) noexcept {
    AcousticEnvironmentParams out{};
    if (!rays || count == 0u) {
        return out;
    }

    float total_weight = 0.0f;
    float hit_weight = 0.0f;
    float weighted_dist_ratio = 0.0f;

    for (std::size_t i = 0u; i < count; ++i) {
        const AcousticRaySample& r = rays[i];
        const float w = r.is_ceiling_ray ? 2.0f : 1.0f;
        total_weight += w;

        const float max_r = std::max(0.5f, r.max_range_m);
        if (r.hit) {
            const float dist = std::clamp(r.distance_m, 0.0f, max_r);
            const float closeness = 1.0f - (dist / max_r);
            // Closer surfaces contribute more strongly to enclosure perception.
            hit_weight += w * (0.45f + 0.55f * closeness);
            weighted_dist_ratio += w * (dist / max_r);
        } else {
            weighted_dist_ratio += w;
        }
    }

    if (total_weight <= 0.0f) {
        return out;
    }

    const float enclosure = std::clamp(hit_weight / total_weight, 0.0f, 1.0f);
    const float avg_dist_norm = std::clamp(weighted_dist_ratio / total_weight, 0.0f, 1.0f);

    out.enclosure_factor = enclosure;
    out.is_indoor = (enclosure >= 0.55f);

    // Outdoor: open long predelay, lower wet tail, larger diffuse space.
    // Indoor: tighter predelay, richer early reflections/wetness, stronger damping.
    out.room_size = lerp_f(0.86f, std::clamp(0.28f + avg_dist_norm * 0.45f, 0.25f, 0.80f), enclosure);
    out.reverb_wet = lerp_f(0.14f, 0.46f, enclosure);
    out.reverb_damping = lerp_f(0.28f, 0.68f, enclosure);
    out.predelay_ms = lerp_f(58.0f, 14.0f, enclosure);
    return out;
}

AudioOcclusionResult compute_audio_occlusion(
    const AudioOcclusionHit* hits,
    std::size_t count
) noexcept {
    AudioOcclusionResult out{};
    if (!hits || count == 0u) {
        return out;
    }

    float occ_accum = 0.0f;
    float db_loss = 0.0f;

    for (std::size_t i = 0u; i < count; ++i) {
        const float thick = std::clamp(hits[i].thickness_m, 0.02f, 2.0f);
        occ_accum += thick * material_occlusion_per_m(hits[i].material);
        db_loss += thick * material_db_loss_per_m(hits[i].material);
    }

    out.occlusion_factor = std::clamp(1.0f - std::exp(-occ_accum), 0.0f, 0.98f);
    // Exponential sweep from 20 kHz down to ~420 Hz under heavy concrete occlusion.
    const float log_min = std::log(420.0f);
    const float log_max = std::log(20000.0f);
    out.lowpass_cutoff_hz = std::exp(lerp_f(log_max, log_min, out.occlusion_factor));
    out.attenuation_db = -std::clamp(db_loss, 0.0f, 30.0f);
    return out;
}

GraphicsPresetSpec get_graphics_preset_spec(GraphicsQualityPreset preset) noexcept {
    GraphicsPresetSpec spec{};
    spec.preset = preset;
    spec.use_occlusion_culling = true;

    switch (preset) {
        case GraphicsQualityPreset::Low:
            spec.fsr_scale = 0.50f;
            spec.fsr_sharpness = 0.45f;
            spec.use_taa = false;
            spec.use_fxaa = true;
            spec.directional_shadow_size = 1024u;
            spec.positional_shadow_size = 1024u;
            spec.shadow_max_distance_m = 60.0f;
            spec.ssao_enabled = false;
            spec.ssil_enabled = false;
            spec.volumetric_fog_enabled = false;
            spec.anisotropic_level = 1u;
            spec.vram_budget_mb = 2048.0f;
            break;
        case GraphicsQualityPreset::Medium:
            spec.fsr_scale = 0.67f;
            spec.fsr_sharpness = 0.30f;
            spec.use_taa = true;
            spec.use_fxaa = false;
            spec.directional_shadow_size = 2048u;
            spec.positional_shadow_size = 2048u;
            spec.shadow_max_distance_m = 90.0f;
            spec.ssao_enabled = true;
            spec.ssil_enabled = false;
            spec.volumetric_fog_enabled = false;
            spec.anisotropic_level = 2u;
            spec.vram_budget_mb = 3072.0f;
            break;
        case GraphicsQualityPreset::High:
            spec.fsr_scale = 0.77f;
            spec.fsr_sharpness = 0.20f;
            spec.use_taa = true;
            spec.use_fxaa = true;
            spec.directional_shadow_size = 4096u;
            spec.positional_shadow_size = 4096u;
            spec.shadow_max_distance_m = 120.0f;
            spec.ssao_enabled = true;
            spec.ssil_enabled = false;
            spec.volumetric_fog_enabled = true;
            spec.anisotropic_level = 4u;
            spec.vram_budget_mb = 4096.0f;
            break;
        case GraphicsQualityPreset::Ultra:
            spec.fsr_scale = 1.00f;
            spec.fsr_sharpness = 0.15f;
            spec.use_taa = true;
            spec.use_fxaa = true;
            spec.directional_shadow_size = 8192u;
            spec.positional_shadow_size = 4096u;
            spec.shadow_max_distance_m = 160.0f;
            spec.ssao_enabled = true;
            spec.ssil_enabled = true;
            spec.volumetric_fog_enabled = true;
            spec.anisotropic_level = 5u;
            spec.vram_budget_mb = 6144.0f;
            break;
    }

    return spec;
}

} // namespace eod::client
