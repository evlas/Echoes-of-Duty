#pragma once

#include "eod/math_types.hpp"
#include "eod/net_packets.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace eod::client {

struct RemoteSnapshotSample {
    std::uint32_t tick{0u};
    Vec3 position{};
    Vec3 velocity{};
    float yaw_rad{0.0f};
    PlayerStance stance{PlayerStance::Standing};
    bool alive{true};
};

struct InterpolatedRemoteState {
    bool valid{false};
    Vec3 position{};
    Vec3 velocity{};
    float yaw_rad{0.0f};
    PlayerStance stance{PlayerStance::Standing};
    bool alive{true};
};

// Fixed-capacity snapshot ring buffer for smooth remote entity interpolation
// with a controlled server-tick delay (default 2 ticks = 33.3 ms at 60 Hz).
class RemoteEntityInterpolator {
public:
    static constexpr std::size_t kMaxSnapshots = 32u;
    static constexpr double kDefaultDelayTicks = 2.0;

    explicit RemoteEntityInterpolator(double delay_ticks = kDefaultDelayTicks) noexcept;

    void clear() noexcept;
    void set_delay_ticks(double delay_ticks) noexcept;
    double delay_ticks() const noexcept { return delay_ticks_; }

    void push_snapshot(
        std::uint32_t tick,
        const Vec3& position,
        const Vec3& velocity,
        float yaw_rad,
        PlayerStance stance,
        bool alive
    ) noexcept;

    // Samples the interpolated state at (latest_server_tick - delay_ticks_).
    InterpolatedRemoteState sample(double current_server_tick) const noexcept;

    std::size_t count() const noexcept { return count_; }

private:
    static float lerp_angle_shortest(float from_rad, float to_rad, float t) noexcept;

    double delay_ticks_{kDefaultDelayTicks};
    std::array<RemoteSnapshotSample, kMaxSnapshots> ring_{};
    std::size_t head_{0u};
    std::size_t count_{0u};
};

} // namespace eod::client
