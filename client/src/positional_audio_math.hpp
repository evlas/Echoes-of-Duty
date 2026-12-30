#pragma once

#include "eod/ballistics.hpp"

#include <cstddef>
#include <cstdint>

namespace eod::client {

struct AcousticRaySample {
    bool hit{false};
    float distance_m{0.0f};
    float max_range_m{30.0f};
    bool is_ceiling_ray{false};
};

struct AcousticEnvironmentParams {
    float enclosure_factor{0.0f};
    bool is_indoor{false};
    float room_size{0.75f};
    float reverb_wet{0.16f};
    float reverb_damping{0.35f};
    float predelay_ms{55.0f};
};

struct AudioOcclusionHit {
    SurfaceMaterial material{SurfaceMaterial::Default};
    float thickness_m{0.15f};
};

struct AudioOcclusionResult {
    float occlusion_factor{0.0f};
    float lowpass_cutoff_hz{20000.0f};
    float attenuation_db{0.0f};
};

enum class GraphicsQualityPreset : std::uint8_t {
    Low = 0,
    Medium = 1,
    High = 2,
    Ultra = 3,
};

struct GraphicsPresetSpec {
    GraphicsQualityPreset preset{GraphicsQualityPreset::High};
    float fsr_scale{0.77f};
    float fsr_sharpness{0.2f};
    bool use_taa{true};
    bool use_fxaa{true};
    bool use_occlusion_culling{true};
    std::uint32_t directional_shadow_size{4096u};
    std::uint32_t positional_shadow_size{4096u};
    float shadow_max_distance_m{120.0f};
    bool ssao_enabled{true};
    bool ssil_enabled{false};
    bool volumetric_fog_enabled{true};
    std::uint32_t anisotropic_level{4u};
    float vram_budget_mb{4096.0f};
};

// Computes indoor/outdoor classification and dynamic reverb parameters from acoustic probes.
AcousticEnvironmentParams compute_acoustic_environment(
    const AcousticRaySample* rays,
    std::size_t count
) noexcept;

// Computes material-weighted wall occlusion (low-pass cutoff + dB attenuation).
AudioOcclusionResult compute_audio_occlusion(
    const AudioOcclusionHit* hits,
    std::size_t count
) noexcept;

// Returns GPU-scalability parameters for Low / Medium / High / Ultra presets.
GraphicsPresetSpec get_graphics_preset_spec(GraphicsQualityPreset preset) noexcept;

} // namespace eod::client
