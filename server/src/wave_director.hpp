#pragma once

#include "bot_ai.hpp"

#include <cstdint>
#include <unordered_set>
#include <vector>

namespace eod::server {

enum class WavePhase : std::uint8_t {
    Idle = 0,
    Intermission = 1,
    Active = 2,
    Completed = 3,
};

struct WaveSpawnRequest {
    std::uint32_t bot_entity_id{0u};
    BotArchetype archetype{BotArchetype::TacticalRifle};
    float max_hp{100.0f};
    std::uint32_t wave_number{1u};
};

struct WaveConfig {
    float intermission_sec{5.0f};
    float spawn_interval_sec{1.25f};
    std::uint32_t max_concurrent_bots{10u};
    std::uint32_t base_bots_per_wave{4u};
    std::uint32_t bots_per_wave_increment{2u};
    std::uint32_t max_waves{0u}; // 0 = endless
    bool enable_melee_zombies{true};
    float bot_base_hp{100.0f};
    float bot_hp_per_wave{12.0f};
};

// Server-authoritative wave director controlling intermissions, escalating spawns, and archetypes.
class WaveDirector {
public:
    explicit WaveDirector(WaveConfig config = {});

    void start() noexcept;
    void reset() noexcept;

    std::vector<WaveSpawnRequest> step(float dt, std::uint32_t alive_player_count);
    void on_bot_killed(std::uint32_t bot_entity_id) noexcept;

    std::uint32_t wave_number() const noexcept { return wave_number_; }
    WavePhase phase() const noexcept { return phase_; }
    std::uint32_t bots_remaining() const noexcept {
        return remaining_to_spawn_ + static_cast<std::uint32_t>(active_bot_ids_.size());
    }
    std::uint32_t active_bot_count() const noexcept {
        return static_cast<std::uint32_t>(active_bot_ids_.size());
    }
    float intermission_timer() const noexcept { return intermission_timer_; }

private:
    void begin_next_wave() noexcept;
    BotArchetype select_archetype(std::uint32_t wave, std::uint32_t spawn_ordinal) const noexcept;

    WaveConfig config_{};
    WavePhase phase_{WavePhase::Idle};
    std::uint32_t wave_number_{0u};
    std::uint32_t remaining_to_spawn_{0u};
    std::uint32_t wave_spawn_ordinal_{0u};
    std::uint32_t next_bot_id_{kBotEntityIdBase};
    float intermission_timer_{0.0f};
    float spawn_timer_{0.0f};
    std::unordered_set<std::uint32_t> active_bot_ids_{};
};

} // namespace eod::server
