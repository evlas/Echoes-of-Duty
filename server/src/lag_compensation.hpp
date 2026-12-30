#pragma once

#include "eod/math_types.hpp"
#include "eod/net_packets.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace eod::server {

struct HitboxHistorySample {
    std::uint32_t tick{0u};
    Vec3 position{};
    float yaw_rad{0.0f};
    PlayerStance stance{PlayerStance::Standing};
    bool alive{true};
};

// Fixed-capacity circular history per peer for Lag Compensation (Rewind).
// At 60 Hz, kMaxRewindTicks = 12 covers exactly 200 ms of rewind window.
class LagCompensationHistory {
public:
    static constexpr std::size_t kHistoryTicks = 16u;
    static constexpr std::uint32_t kMaxRewindTicks = 12u; // ~200 ms at 60 Hz

    LagCompensationHistory() = default;

    void record_tick(
        std::uint32_t peer_id,
        std::uint32_t tick,
        const Vec3& position,
        float yaw_rad,
        PlayerStance stance,
        bool alive
    );

    void remove_peer(std::uint32_t peer_id);

    // Samples the historical hitbox state at requested_tick, clamped to
    // [current_tick - kMaxRewindTicks, current_tick].
    bool sample_at_tick(
        std::uint32_t peer_id,
        std::uint32_t requested_tick,
        std::uint32_t current_tick,
        HitboxHistorySample& out_sample
    ) const noexcept;

    std::size_t tracked_peer_count() const noexcept { return buffers_.size(); }

private:
    struct PeerRing {
        std::array<HitboxHistorySample, kHistoryTicks> samples{};
        std::size_t head{0u};
        std::size_t count{0u};
    };

    std::unordered_map<std::uint32_t, PeerRing> buffers_{};
};

} // namespace eod::server
