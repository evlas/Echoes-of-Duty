#include "lag_compensation.hpp"

#include "eod/simulation_constants.hpp"

#include <cmath>

namespace eod::server {

namespace {

float lerp_angle_shortest(float from_rad, float to_rad, float t) noexcept {
    float diff = std::fmod(to_rad - from_rad, kTwoPi);
    if (diff > kPi) {
        diff -= kTwoPi;
    } else if (diff < -kPi) {
        diff += kTwoPi;
    }
    return from_rad + diff * t;
}

} // namespace

void LagCompensationHistory::record_tick(
    std::uint32_t peer_id,
    std::uint32_t tick,
    const Vec3& position,
    float yaw_rad,
    PlayerStance stance,
    bool alive
) {
    PeerRing& ring = buffers_[peer_id];
    const HitboxHistorySample sample{tick, position, yaw_rad, stance, alive};

    if (ring.count > 0u) {
        const std::size_t newest_idx = (ring.head + ring.count - 1u) % kHistoryTicks;
        if (ring.samples[newest_idx].tick == tick) {
            ring.samples[newest_idx] = sample;
            return;
        }
    }

    if (ring.count < kHistoryTicks) {
        ring.samples[(ring.head + ring.count) % kHistoryTicks] = sample;
        ++ring.count;
    } else {
        ring.samples[ring.head] = sample;
        ring.head = (ring.head + 1u) % kHistoryTicks;
    }
}

void LagCompensationHistory::remove_peer(std::uint32_t peer_id) {
    buffers_.erase(peer_id);
}

bool LagCompensationHistory::sample_at_tick(
    std::uint32_t peer_id,
    std::uint32_t requested_tick,
    std::uint32_t current_tick,
    HitboxHistorySample& out_sample
) const noexcept {
    const auto it = buffers_.find(peer_id);
    if (it == buffers_.end() || it->second.count == 0u) {
        return false;
    }

    // Clamp rewind request to [current_tick - kMaxRewindTicks, current_tick].
    const std::uint32_t min_allowed = current_tick > kMaxRewindTicks ? (current_tick - kMaxRewindTicks) : 0u;
    std::uint32_t target_tick = requested_tick;
    if (target_tick < min_allowed) {
        target_tick = min_allowed;
    } else if (target_tick > current_tick) {
        target_tick = current_tick;
    }

    const PeerRing& ring = it->second;
    const HitboxHistorySample& oldest = ring.samples[ring.head];
    const HitboxHistorySample& newest = ring.samples[(ring.head + ring.count - 1u) % kHistoryTicks];

    if (target_tick <= oldest.tick) {
        out_sample = oldest;
        return true;
    }
    if (target_tick >= newest.tick) {
        out_sample = newest;
        return true;
    }

    for (std::size_t i = 0u; i + 1u < ring.count; ++i) {
        const HitboxHistorySample& a = ring.samples[(ring.head + i) % kHistoryTicks];
        const HitboxHistorySample& b = ring.samples[(ring.head + i + 1u) % kHistoryTicks];
        if (target_tick == a.tick) {
            out_sample = a;
            return true;
        }
        if (target_tick == b.tick) {
            out_sample = b;
            return true;
        }
        if (target_tick > a.tick && target_tick < b.tick) {
            const float t = static_cast<float>(target_tick - a.tick) / static_cast<float>(b.tick - a.tick);
            out_sample.tick = target_tick;
            out_sample.position = lerp_v3(a.position, b.position, t);
            out_sample.yaw_rad = lerp_angle_shortest(a.yaw_rad, b.yaw_rad, t);
            out_sample.stance = t < 0.5f ? a.stance : b.stance;
            out_sample.alive = a.alive && b.alive;
            return true;
        }
    }

    out_sample = newest;
    return true;
}

} // namespace eod::server
