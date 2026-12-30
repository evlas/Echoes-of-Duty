#include "wave_director.hpp"

#include <algorithm>

namespace eod::server {

WaveDirector::WaveDirector(WaveConfig config) : config_(config) {}

void WaveDirector::start() noexcept {
    if (phase_ != WavePhase::Idle) {
        return;
    }
    phase_ = WavePhase::Intermission;
    intermission_timer_ = config_.intermission_sec;
}

void WaveDirector::reset() noexcept {
    phase_ = WavePhase::Idle;
    wave_number_ = 0u;
    remaining_to_spawn_ = 0u;
    wave_spawn_ordinal_ = 0u;
    next_bot_id_ = kBotEntityIdBase;
    intermission_timer_ = 0.0f;
    spawn_timer_ = 0.0f;
    active_bot_ids_.clear();
}

std::vector<WaveSpawnRequest> WaveDirector::step(float dt, std::uint32_t alive_player_count) {
    std::vector<WaveSpawnRequest> spawns;
    if (alive_player_count == 0u || phase_ == WavePhase::Idle || phase_ == WavePhase::Completed) {
        return spawns;
    }

    const float safe_dt = std::max(0.0f, dt);

    bool wave_started_this_step = false;
    if (phase_ == WavePhase::Intermission) {
        intermission_timer_ -= safe_dt;
        if (intermission_timer_ <= 0.0f) {
            intermission_timer_ = 0.0f;
            begin_next_wave();
            wave_started_this_step = true;
        } else {
            return spawns;
        }
    }

    if (phase_ == WavePhase::Active) {
        if (remaining_to_spawn_ > 0u && active_bot_ids_.size() < config_.max_concurrent_bots) {
            if (!wave_started_this_step) {
                spawn_timer_ -= safe_dt;
            }
            while (spawn_timer_ <= 0.0f &&
                   remaining_to_spawn_ > 0u &&
                   active_bot_ids_.size() < config_.max_concurrent_bots) {
                WaveSpawnRequest req{};
                req.bot_entity_id = next_bot_id_++;
                req.wave_number = wave_number_;
                req.archetype = select_archetype(wave_number_, wave_spawn_ordinal_++);
                req.max_hp = config_.bot_base_hp +
                             static_cast<float>(wave_number_ > 0u ? wave_number_ - 1u : 0u) * config_.bot_hp_per_wave;
                active_bot_ids_.insert(req.bot_entity_id);
                spawns.push_back(req);
                --remaining_to_spawn_;
                spawn_timer_ += std::max(0.05f, config_.spawn_interval_sec);
            }
        }

        if (remaining_to_spawn_ == 0u && active_bot_ids_.empty()) {
            if (config_.max_waves > 0u && wave_number_ >= config_.max_waves) {
                phase_ = WavePhase::Completed;
            } else {
                phase_ = WavePhase::Intermission;
                intermission_timer_ = config_.intermission_sec;
            }
        }
    }

    return spawns;
}

void WaveDirector::on_bot_killed(std::uint32_t bot_entity_id) noexcept {
    if (active_bot_ids_.erase(bot_entity_id) == 0u) {
        return;
    }
    if (phase_ == WavePhase::Active && remaining_to_spawn_ == 0u && active_bot_ids_.empty()) {
        if (config_.max_waves > 0u && wave_number_ >= config_.max_waves) {
            phase_ = WavePhase::Completed;
        } else {
            phase_ = WavePhase::Intermission;
            intermission_timer_ = config_.intermission_sec;
        }
    }
}

void WaveDirector::begin_next_wave() noexcept {
    ++wave_number_;
    phase_ = WavePhase::Active;
    wave_spawn_ordinal_ = 0u;
    remaining_to_spawn_ = config_.base_bots_per_wave +
                          (wave_number_ - 1u) * config_.bots_per_wave_increment;
    spawn_timer_ = 0.0f; // Spawn first bot immediately when wave starts.
}

BotArchetype WaveDirector::select_archetype(std::uint32_t wave, std::uint32_t spawn_ordinal) const noexcept {
    if (config_.enable_melee_zombies && wave >= 2u) {
        // Introduce melee/zombie rushers starting wave 2 (roughly 1 in 2 or 1 in 3).
        const std::uint32_t period = (wave >= 4u) ? 2u : 3u;
        if ((spawn_ordinal % period) == 1u) {
            return BotArchetype::MeleeZombie;
        }
    }
    return BotArchetype::TacticalRifle;
}

} // namespace eod::server
