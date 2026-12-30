#include "remote_interpolator.hpp"

#include "eod/simulation_constants.hpp"

#include <cmath>

namespace eod::client {

RemoteEntityInterpolator::RemoteEntityInterpolator(double delay_ticks) noexcept
    : delay_ticks_(delay_ticks >= 0.0 ? delay_ticks : kDefaultDelayTicks) {}

void RemoteEntityInterpolator::clear() noexcept {
    head_ = 0u;
    count_ = 0u;
}

void RemoteEntityInterpolator::set_delay_ticks(double delay_ticks) noexcept {
    delay_ticks_ = delay_ticks >= 0.0 ? delay_ticks : 0.0;
}

float RemoteEntityInterpolator::lerp_angle_shortest(float from_rad, float to_rad, float t) noexcept {
    float diff = std::fmod(to_rad - from_rad, kTwoPi);
    if (diff > kPi) {
        diff -= kTwoPi;
    } else if (diff < -kPi) {
        diff += kTwoPi;
    }
    return from_rad + diff * t;
}

void RemoteEntityInterpolator::push_snapshot(
    std::uint32_t tick,
    const Vec3& position,
    const Vec3& velocity,
    float yaw_rad,
    PlayerStance stance,
    bool alive
) noexcept {
    // Reject out-of-order stale snapshots older than the newest stored tick.
    if (count_ > 0u) {
        const std::size_t newest_idx = (head_ + count_ - 1u) % kMaxSnapshots;
        if (tick < ring_[newest_idx].tick) {
            return;
        }
        if (tick == ring_[newest_idx].tick) {
            ring_[newest_idx] = {tick, position, velocity, yaw_rad, stance, alive};
            return;
        }
    }

    const RemoteSnapshotSample sample{tick, position, velocity, yaw_rad, stance, alive};
    if (count_ < kMaxSnapshots) {
        ring_[(head_ + count_) % kMaxSnapshots] = sample;
        ++count_;
    } else {
        ring_[head_] = sample;
        head_ = (head_ + 1u) % kMaxSnapshots;
    }
}

InterpolatedRemoteState RemoteEntityInterpolator::sample(double current_server_tick) const noexcept {
    InterpolatedRemoteState out{};
    if (count_ == 0u) {
        return out;
    }

    out.valid = true;
    const double target_tick = current_server_tick - delay_ticks_;

    const RemoteSnapshotSample& oldest = ring_[head_];
    const RemoteSnapshotSample& newest = ring_[(head_ + count_ - 1u) % kMaxSnapshots];

    if (count_ == 1u || target_tick <= static_cast<double>(oldest.tick)) {
        out.position = oldest.position;
        out.velocity = oldest.velocity;
        out.yaw_rad = oldest.yaw_rad;
        out.stance = oldest.stance;
        out.alive = oldest.alive;
        return out;
    }

    if (target_tick >= static_cast<double>(newest.tick)) {
        out.position = newest.position;
        out.velocity = newest.velocity;
        out.yaw_rad = newest.yaw_rad;
        out.stance = newest.stance;
        out.alive = newest.alive;
        return out;
    }

    // Find bracketing snapshots [a, b] where a.tick <= target_tick <= b.tick.
    for (std::size_t i = 0u; i + 1u < count_; ++i) {
        const RemoteSnapshotSample& a = ring_[(head_ + i) % kMaxSnapshots];
        const RemoteSnapshotSample& b = ring_[(head_ + i + 1u) % kMaxSnapshots];
        if (target_tick >= static_cast<double>(a.tick) && target_tick <= static_cast<double>(b.tick)) {
            const double span = static_cast<double>(b.tick - a.tick);
            const float t = span > 1e-6 ? clamp_f(static_cast<float>((target_tick - static_cast<double>(a.tick)) / span), 0.0f, 1.0f) : 0.0f;
            out.position = lerp_v3(a.position, b.position, t);
            out.velocity = lerp_v3(a.velocity, b.velocity, t);
            out.yaw_rad = lerp_angle_shortest(a.yaw_rad, b.yaw_rad, t);
            out.stance = t < 0.5f ? a.stance : b.stance;
            out.alive = a.alive && b.alive;
            return out;
        }
    }

    out.position = newest.position;
    out.velocity = newest.velocity;
    out.yaw_rad = newest.yaw_rad;
    out.stance = newest.stance;
    out.alive = newest.alive;
    return out;
}

} // namespace eod::client
