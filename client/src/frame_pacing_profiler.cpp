#include "frame_pacing_profiler.hpp"

#include <algorithm>
#include <cmath>

namespace eod::client {

void FramePacingProfiler::reset() noexcept {
    frametimes_ms_.fill(0.0f);
    head_ = 0u;
    count_ = 0u;
    last_frametime_ms_ = 0.0f;
    last_physics_ms_ = 0.0f;
    last_draw_calls_ = 0u;
    last_vram_used_mb_ = 0.0f;
    has_rtt_ = false;
    prev_rtt_ms_ = 0.0f;
    ping_ms_ = 0.0f;
    jitter_ms_ = 0.0f;
}

void FramePacingProfiler::push_frame_sample(
    float dt_sec,
    float physics_ms,
    std::uint32_t draw_calls,
    float vram_used_mb
) noexcept {
    if (!std::isfinite(dt_sec) || dt_sec <= 0.0f) {
        return;
    }

    const float ft_ms = std::clamp(dt_sec * 1000.0f, 0.05f, 500.0f);
    frametimes_ms_[head_] = ft_ms;
    head_ = (head_ + 1u) % kWindowSize;
    if (count_ < kWindowSize) {
        ++count_;
    }

    last_frametime_ms_ = ft_ms;
    last_physics_ms_ = std::isfinite(physics_ms) ? std::max(0.0f, physics_ms) : 0.0f;
    last_draw_calls_ = draw_calls;
    last_vram_used_mb_ = std::isfinite(vram_used_mb) ? std::max(0.0f, vram_used_mb) : 0.0f;
}

void FramePacingProfiler::push_network_rtt(float rtt_ms) noexcept {
    if (!std::isfinite(rtt_ms) || rtt_ms < 0.0f) {
        return;
    }

    if (!has_rtt_) {
        has_rtt_ = true;
        prev_rtt_ms_ = rtt_ms;
        ping_ms_ = rtt_ms;
        jitter_ms_ = 0.0f;
        return;
    }

    // RFC 3550 smoothed jitter estimator: J += (|D| - J) / 16
    const float diff = std::fabs(rtt_ms - prev_rtt_ms_);
    jitter_ms_ += (diff - jitter_ms_) / 16.0f;
    prev_rtt_ms_ = rtt_ms;
    ping_ms_ = ping_ms_ * 0.75f + rtt_ms * 0.25f;
}

ProfilingSnapshot FramePacingProfiler::compute_snapshot() const noexcept {
    ProfilingSnapshot snap{};
    snap.physics_ms = last_physics_ms_;
    snap.draw_calls = last_draw_calls_;
    snap.vram_used_mb = last_vram_used_mb_;
    snap.ping_ms = ping_ms_;
    snap.jitter_ms = jitter_ms_;

    if (count_ == 0u) {
        return snap;
    }

    std::array<float, kWindowSize> sorted{};
    float sum_ms = 0.0f;
    for (std::size_t i = 0u; i < count_; ++i) {
        const float v = frametimes_ms_[i];
        sorted[i] = v;
        sum_ms += v;
    }
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(count_));

    const float avg_ms = sum_ms / static_cast<float>(count_);
    const std::size_t p99_idx = std::min(
        count_ - 1u,
        static_cast<std::size_t>(std::ceil(static_cast<double>(count_) * 0.99)) - 1u
    );
    const float p99_ms = sorted[p99_idx];

    snap.avg_frametime_ms = avg_ms;
    snap.current_fps = (last_frametime_ms_ > 0.0f) ? (1000.0f / last_frametime_ms_) : 0.0f;
    snap.avg_fps = (avg_ms > 0.0f) ? (1000.0f / avg_ms) : 0.0f;
    snap.frametime_1_percent_low_ms = p99_ms;
    snap.fps_1_percent_low = (p99_ms > 0.0f) ? (1000.0f / p99_ms) : 0.0f;
    return snap;
}

ProfilingChecklistReport FramePacingProfiler::evaluate_checklist(float vram_budget_mb) const noexcept {
    const ProfilingSnapshot s = compute_snapshot();
    ProfilingChecklistReport rep{};

    if (s.fps_1_percent_low >= 60.0f) {
        rep.frame_pacing = ChecklistStatus::Pass;
    } else if (s.fps_1_percent_low >= 45.0f) {
        rep.frame_pacing = ChecklistStatus::Warn;
    } else {
        rep.frame_pacing = ChecklistStatus::Fail;
    }

    if (s.physics_ms <= 4.0f) {
        rep.physics_budget = ChecklistStatus::Pass;
    } else if (s.physics_ms <= 8.0f) {
        rep.physics_budget = ChecklistStatus::Warn;
    } else {
        rep.physics_budget = ChecklistStatus::Fail;
    }

    if (s.draw_calls <= 1500u) {
        rep.draw_calls = ChecklistStatus::Pass;
    } else if (s.draw_calls <= 2500u) {
        rep.draw_calls = ChecklistStatus::Warn;
    } else {
        rep.draw_calls = ChecklistStatus::Fail;
    }

    const float safe_budget = std::max(256.0f, vram_budget_mb);
    if (s.vram_used_mb <= safe_budget) {
        rep.vram_budget = ChecklistStatus::Pass;
    } else if (s.vram_used_mb <= safe_budget * 1.15f) {
        rep.vram_budget = ChecklistStatus::Warn;
    } else {
        rep.vram_budget = ChecklistStatus::Fail;
    }

    if (s.ping_ms <= 80.0f && s.jitter_ms <= 15.0f) {
        rep.network_health = ChecklistStatus::Pass;
    } else if (s.ping_ms <= 130.0f && s.jitter_ms <= 30.0f) {
        rep.network_health = ChecklistStatus::Warn;
    } else {
        rep.network_health = ChecklistStatus::Fail;
    }

    return rep;
}

} // namespace eod::client
