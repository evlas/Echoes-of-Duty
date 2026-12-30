#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace eod::client {

enum class ChecklistStatus : std::uint8_t {
    Pass = 0,
    Warn = 1,
    Fail = 2,
};

struct ProfilingSnapshot {
    float current_fps{0.0f};
    float avg_fps{0.0f};
    float avg_frametime_ms{0.0f};
    float fps_1_percent_low{0.0f};
    float frametime_1_percent_low_ms{0.0f};
    float physics_ms{0.0f};
    std::uint32_t draw_calls{0u};
    float vram_used_mb{0.0f};
    float ping_ms{0.0f};
    float jitter_ms{0.0f};
};

struct ProfilingChecklistReport {
    ChecklistStatus frame_pacing{ChecklistStatus::Pass};
    ChecklistStatus physics_budget{ChecklistStatus::Pass};
    ChecklistStatus draw_calls{ChecklistStatus::Pass};
    ChecklistStatus vram_budget{ChecklistStatus::Pass};
    ChecklistStatus network_health{ChecklistStatus::Pass};

    bool all_passing() const noexcept {
        return frame_pacing == ChecklistStatus::Pass &&
               physics_budget == ChecklistStatus::Pass &&
               draw_calls == ChecklistStatus::Pass &&
               vram_budget == ChecklistStatus::Pass &&
               network_health == ChecklistStatus::Pass;
    }
};

// Allocation-free rolling frame-pacing & UDP network jitter profiler.
class FramePacingProfiler {
public:
    static constexpr std::size_t kWindowSize = 256u;

    FramePacingProfiler() = default;

    void reset() noexcept;

    void push_frame_sample(
        float dt_sec,
        float physics_ms,
        std::uint32_t draw_calls,
        float vram_used_mb
    ) noexcept;

    // Updates EWMA RTT and RFC 3550 smoothed interarrival jitter.
    void push_network_rtt(float rtt_ms) noexcept;

    ProfilingSnapshot compute_snapshot() const noexcept;
    ProfilingChecklistReport evaluate_checklist(float vram_budget_mb) const noexcept;

    std::size_t sample_count() const noexcept { return count_; }

private:
    std::array<float, kWindowSize> frametimes_ms_{};
    std::size_t head_{0u};
    std::size_t count_{0u};

    float last_frametime_ms_{0.0f};
    float last_physics_ms_{0.0f};
    std::uint32_t last_draw_calls_{0u};
    float last_vram_used_mb_{0.0f};

    bool has_rtt_{false};
    float prev_rtt_ms_{0.0f};
    float ping_ms_{0.0f};
    float jitter_ms_{0.0f};
};

} // namespace eod::client
