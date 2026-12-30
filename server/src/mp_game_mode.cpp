#include "mp_game_mode.hpp"

#include <algorithm>
#include <cmath>

namespace eod::server {

namespace {

constexpr float kCaptureDurationSec = 5.0f;
constexpr float kDominationTickIntervalSec = 5.0f;
constexpr float kHardpointRotateIntervalSec = 60.0f;
constexpr float kGunfirePingDurationSec = 2.5f;
constexpr float kArtilleryRadiusM = 7.5f;
constexpr float kArtilleryMaxDamage = 160.0f;
constexpr float kArtilleryMinDamage = 60.0f;

inline float horiz_dist(const Vec3& a, const Vec3& b) noexcept {
    const float dx = b.x - a.x;
    const float dz = b.z - a.z;
    return std::sqrt(dx * dx + dz * dz);
}

inline std::uint32_t killstreak_score_bonus(std::uint32_t streak_count) noexcept {
    if (streak_count <= 1u) {
        return 0u;
    }
    if (streak_count == 2u) {
        return 50u;
    }
    if (streak_count == 3u) {
        return 100u;
    }
    if (streak_count == 4u) {
        return 150u;
    }
    return 200u;
}

} // namespace

ScorestreakSpec get_scorestreak_spec(ScorestreakType type) noexcept {
    switch (type) {
        case ScorestreakType::SpyPlane:
            return {ScorestreakType::SpyPlane, 1000u, 30.0f, 90.0f};
        case ScorestreakType::CounterSpyPlane:
            return {ScorestreakType::CounterSpyPlane, 1200u, 30.0f, 90.0f};
        case ScorestreakType::ArtilleryStrike:
            return {ScorestreakType::ArtilleryStrike, 2400u, 4.0f, 90.0f};
    }
    return {ScorestreakType::SpyPlane, 1000u, 30.0f, 90.0f};
}

MpMatchManager::MpMatchManager(MpGameModeType mode) : mode_(mode) {
    switch (mode_) {
        case MpGameModeType::TeamDeathmatch:
            score_limit_ = 100u;
            break;
        case MpGameModeType::Domination:
            score_limit_ = 200u;
            break;
        case MpGameModeType::Hardpoint:
            score_limit_ = 250u;
            break;
    }
}

void MpMatchManager::set_objectives(std::vector<ObjectivePointState> objectives) {
    objectives_ = std::move(objectives);
    active_hardpoint_idx_ = 0u;
    hardpoint_rotate_timer_ = kHardpointRotateIntervalSec;
    hardpoint_score_timer_ = 0.0f;
    domination_tick_timer_ = 0.0f;

    for (std::size_t i = 0u; i < objectives_.size(); ++i) {
        objectives_[i].owner = TeamId::None;
        objectives_[i].capturing_team = TeamId::None;
        objectives_[i].capture_progress = 0.0f;
        objectives_[i].contested = false;
        objectives_[i].active = (mode_ == MpGameModeType::Domination) ||
                                (mode_ == MpGameModeType::Hardpoint && i == 0u);
    }
}

void MpMatchManager::register_player(std::uint32_t peer_id, TeamId team) {
    TeamId assigned = team;
    if (assigned == TeamId::None) {
        std::size_t alpha_cnt = 0u;
        std::size_t bravo_cnt = 0u;
        for (const auto& [_, rec] : players_) {
            if (rec.team == TeamId::Alpha) {
                ++alpha_cnt;
            } else if (rec.team == TeamId::Bravo) {
                ++bravo_cnt;
            }
        }
        assigned = (alpha_cnt <= bravo_cnt) ? TeamId::Alpha : TeamId::Bravo;
    }

    MpPlayerRecord rec{};
    rec.peer_id = peer_id;
    rec.team = assigned;
    rec.hp = kBocwMaxHp;
    rec.alive = true;
    rec.next_unlock_scores = {
        get_scorestreak_spec(ScorestreakType::SpyPlane).cost,
        get_scorestreak_spec(ScorestreakType::CounterSpyPlane).cost,
        get_scorestreak_spec(ScorestreakType::ArtilleryStrike).cost,
    };
    players_[peer_id] = rec;
}

void MpMatchManager::remove_player(std::uint32_t peer_id) {
    players_.erase(peer_id);
}

WeaponDataConfig MpMatchManager::set_player_loadout(std::uint32_t peer_id, const GunsmithLoadout& loadout) {
    WeaponDataConfig base = WeaponDataConfig::make_assault_rifle();
    if (loadout.weapon_id == 2u) {
        base = WeaponDataConfig::make_smg();
    } else if (loadout.weapon_id == 3u) {
        base = WeaponDataConfig::make_marksman_rifle();
    } else if (loadout.weapon_id == 4u) {
        base = WeaponDataConfig::make_sidearm();
    }
    auto it = players_.find(peer_id);
    if (it != players_.end()) {
        it->second.loadout = loadout;
    }
    return apply_gunsmith_loadout(base, loadout);
}

void MpMatchManager::on_player_damaged(std::uint32_t peer_id, float damage) noexcept {
    auto it = players_.find(peer_id);
    if (it == players_.end() || !it->second.alive || damage <= 0.0f) {
        return;
    }
    it->second.hp = std::max(0.0f, it->second.hp - damage);
    it->second.time_since_damaged_sec = 0.0f;
    if (it->second.hp <= 0.0f) {
        it->second.alive = false;
    }
}

void MpMatchManager::on_player_killed(std::uint32_t killer_id, std::uint32_t victim_id) {
    auto v_it = players_.find(victim_id);
    if (v_it != players_.end()) {
        v_it->second.alive = false;
        v_it->second.hp = 0.0f;
        ++v_it->second.deaths;
        // BOCW rule: killstreak bonus resets on death, persistent score does NOT.
        v_it->second.current_killstreak = 0u;
    }

    auto k_it = players_.find(killer_id);
    if (k_it != players_.end() && killer_id != victim_id) {
        ++k_it->second.kills;
        ++k_it->second.current_killstreak;
        k_it->second.persistent_score += 50u + killstreak_score_bonus(k_it->second.current_killstreak);
        if (mode_ == MpGameModeType::TeamDeathmatch && k_it->second.team != TeamId::None) {
            team_scores_[team_index(k_it->second.team)] += 1u;
            check_victory();
        }
    }
}

void MpMatchManager::on_player_respawned(std::uint32_t peer_id) noexcept {
    auto it = players_.find(peer_id);
    if (it == players_.end()) {
        return;
    }
    it->second.alive = true;
    it->second.hp = kBocwMaxHp;
    it->second.time_since_damaged_sec = 0.0f;
}

void MpMatchManager::on_player_fired(std::uint32_t shooter_id, const Vec3& position) {
    auto it = players_.find(shooter_id);
    if (it == players_.end() || !it->second.alive) {
        return;
    }
    // Suppressed Gunsmith muzzle suppresses gunfire mini-map radar pings.
    if (it->second.loadout.is_suppressed()) {
        return;
    }
    radar_pings_.push_back({shooter_id, it->second.team, position, kGunfirePingDurationSec, true});
}

bool MpMatchManager::can_activate_scorestreak(std::uint32_t peer_id, ScorestreakType streak) const noexcept {
    auto it = players_.find(peer_id);
    if (it == players_.end()) {
        return false;
    }
    const std::size_t idx = static_cast<std::size_t>(streak);
    if (idx >= 3u) {
        return false;
    }
    return it->second.persistent_score >= it->second.next_unlock_scores[idx] &&
           it->second.streak_cooldowns[idx] <= 0.0f;
}

std::vector<ArtilleryHit> MpMatchManager::activate_scorestreak(
    std::uint32_t peer_id,
    ScorestreakType streak,
    const Vec3& target_pos,
    const std::unordered_map<std::uint32_t, Vec3>& player_positions
) {
    std::vector<ArtilleryHit> hits;
    if (!can_activate_scorestreak(peer_id, streak)) {
        return hits;
    }

    auto it = players_.find(peer_id);
    const std::size_t idx = static_cast<std::size_t>(streak);
    const ScorestreakSpec spec = get_scorestreak_spec(streak);
    it->second.streak_cooldowns[idx] = spec.cooldown_sec;
    it->second.next_unlock_scores[idx] += spec.cost;

    const TeamId user_team = it->second.team;
    const std::size_t t_idx = team_index(user_team);

    if (streak == ScorestreakType::SpyPlane) {
        spy_plane_timers_[t_idx] = std::max(spy_plane_timers_[t_idx], spec.duration_sec);
    } else if (streak == ScorestreakType::CounterSpyPlane) {
        counter_spy_timers_[t_idx] = std::max(counter_spy_timers_[t_idx], spec.duration_sec);
    } else if (streak == ScorestreakType::ArtilleryStrike) {
        for (const auto& [tid, rec] : players_) {
            if (!rec.alive || rec.team == user_team) {
                continue;
            }
            const auto pos_it = player_positions.find(tid);
            if (pos_it == player_positions.end()) {
                continue;
            }
            const float d = horiz_dist(target_pos, pos_it->second);
            if (d <= kArtilleryRadiusM) {
                const float frac = 1.0f - (d / kArtilleryRadiusM);
                const float dmg = kArtilleryMinDamage + (kArtilleryMaxDamage - kArtilleryMinDamage) * frac;
                hits.push_back({tid, dmg});
            }
        }
    }

    return hits;
}

void MpMatchManager::step(float dt, const std::unordered_map<std::uint32_t, Vec3>& player_positions) {
    if (dt <= 0.0f || match_over_) {
        return;
    }

    match_time_remaining_sec_ = std::max(0.0f, match_time_remaining_sec_ - dt);

    for (std::size_t t = 0u; t < 2u; ++t) {
        spy_plane_timers_[t] = std::max(0.0f, spy_plane_timers_[t] - dt);
        counter_spy_timers_[t] = std::max(0.0f, counter_spy_timers_[t] - dt);
    }

    for (auto& [_, rec] : players_) {
        for (float& cd : rec.streak_cooldowns) {
            cd = std::max(0.0f, cd - dt);
        }
        if (rec.alive) {
            rec.time_since_damaged_sec += dt;
            if (rec.time_since_damaged_sec >= kBocwHealthRegenDelaySec && rec.hp < kBocwMaxHp) {
                rec.hp = std::min(kBocwMaxHp, rec.hp + kBocwHealthRegenPerSec * dt);
            }
        }
    }

    // Decay gunfire radar pings
    for (std::size_t i = radar_pings_.size(); i > 0u; --i) {
        radar_pings_[i - 1u].remaining_sec -= dt;
        if (radar_pings_[i - 1u].remaining_sec <= 0.0f) {
            radar_pings_.erase(radar_pings_.begin() + static_cast<std::ptrdiff_t>(i - 1u));
        }
    }

    if (mode_ == MpGameModeType::Domination) {
        update_domination(dt, player_positions);
    } else if (mode_ == MpGameModeType::Hardpoint) {
        update_hardpoint(dt, player_positions);
    }

    check_victory();
}

void MpMatchManager::update_domination(float dt, const std::unordered_map<std::uint32_t, Vec3>& player_positions) {
    for (auto& obj : objectives_) {
        if (!obj.active) {
            continue;
        }
        std::vector<std::uint32_t> alpha_in;
        std::vector<std::uint32_t> bravo_in;
        for (const auto& [pid, rec] : players_) {
            if (!rec.alive) {
                continue;
            }
            const auto pit = player_positions.find(pid);
            if (pit == player_positions.end()) {
                continue;
            }
            if (horiz_dist(obj.position, pit->second) <= obj.radius_m) {
                if (rec.team == TeamId::Alpha) {
                    alpha_in.push_back(pid);
                } else if (rec.team == TeamId::Bravo) {
                    bravo_in.push_back(pid);
                }
            }
        }

        if (!alpha_in.empty() && !bravo_in.empty()) {
            obj.contested = true;
            continue;
        }
        obj.contested = false;

        const bool has_alpha = !alpha_in.empty();
        const bool has_bravo = !bravo_in.empty();
        if (!has_alpha && !has_bravo) {
            continue;
        }

        const TeamId capturer = has_alpha ? TeamId::Alpha : TeamId::Bravo;
        if (obj.owner == capturer) {
            obj.capturing_team = TeamId::None;
            obj.capture_progress = 1.0f;
            continue;
        }

        if (obj.capturing_team != capturer) {
            obj.capturing_team = capturer;
            obj.capture_progress = 0.0f;
        }
        obj.capture_progress = std::min(1.0f, obj.capture_progress + dt / kCaptureDurationSec);
        if (obj.capture_progress >= 1.0f) {
            obj.owner = capturer;
            obj.capturing_team = TeamId::None;
            const auto& squad = has_alpha ? alpha_in : bravo_in;
            for (const std::uint32_t pid : squad) {
                auto it = players_.find(pid);
                if (it != players_.end()) {
                    it->second.persistent_score += 200u;
                }
            }
        }
    }

    domination_tick_timer_ += dt;
    while (domination_tick_timer_ >= kDominationTickIntervalSec) {
        domination_tick_timer_ -= kDominationTickIntervalSec;
        for (const auto& obj : objectives_) {
            if (obj.owner != TeamId::None) {
                team_scores_[team_index(obj.owner)] += 1u;
            }
        }
    }
}

void MpMatchManager::update_hardpoint(float dt, const std::unordered_map<std::uint32_t, Vec3>& player_positions) {
    if (objectives_.empty()) {
        return;
    }

    hardpoint_rotate_timer_ -= dt;
    if (hardpoint_rotate_timer_ <= 0.0f) {
        hardpoint_rotate_timer_ = kHardpointRotateIntervalSec;
        objectives_[active_hardpoint_idx_].active = false;
        objectives_[active_hardpoint_idx_].owner = TeamId::None;
        objectives_[active_hardpoint_idx_].contested = false;
        active_hardpoint_idx_ = (active_hardpoint_idx_ + 1u) % objectives_.size();
        objectives_[active_hardpoint_idx_].active = true;
    }

    ObjectivePointState& hp = objectives_[active_hardpoint_idx_];
    bool has_alpha = false;
    bool has_bravo = false;
    for (const auto& [pid, rec] : players_) {
        if (!rec.alive) {
            continue;
        }
        const auto pit = player_positions.find(pid);
        if (pit == player_positions.end()) {
            continue;
        }
        if (horiz_dist(hp.position, pit->second) <= hp.radius_m) {
            if (rec.team == TeamId::Alpha) {
                has_alpha = true;
            } else if (rec.team == TeamId::Bravo) {
                has_bravo = true;
            }
        }
    }

    if (has_alpha && has_bravo) {
        hp.contested = true;
        return;
    }
    hp.contested = false;

    if (has_alpha || has_bravo) {
        hp.owner = has_alpha ? TeamId::Alpha : TeamId::Bravo;
        hardpoint_score_timer_ += dt;
        while (hardpoint_score_timer_ >= 1.0f) {
            hardpoint_score_timer_ -= 1.0f;
            team_scores_[team_index(hp.owner)] += 1u;
        }
    } else {
        hp.owner = TeamId::None;
    }
}

void MpMatchManager::check_victory() noexcept {
    if (match_over_) {
        return;
    }
    if (team_scores_[0] >= score_limit_) {
        match_over_ = true;
        winning_team_ = TeamId::Alpha;
    } else if (team_scores_[1] >= score_limit_) {
        match_over_ = true;
        winning_team_ = TeamId::Bravo;
    } else if (match_time_remaining_sec_ <= 0.0f) {
        match_over_ = true;
        if (team_scores_[0] > team_scores_[1]) {
            winning_team_ = TeamId::Alpha;
        } else if (team_scores_[1] > team_scores_[0]) {
            winning_team_ = TeamId::Bravo;
        } else {
            winning_team_ = TeamId::None;
        }
    }
}

MinimapSnapshot MpMatchManager::build_minimap_blips_for_team(
    TeamId viewer_team,
    const std::unordered_map<std::uint32_t, Vec3>& player_positions
) const {
    MinimapSnapshot snap{};
    const TeamId enemy_team = (viewer_team == TeamId::Alpha) ? TeamId::Bravo : TeamId::Alpha;
    if (counter_spy_timers_[team_index(enemy_team)] > 0.0f) {
        snap.jammed = true;
        return snap;
    }

    snap.spy_plane_active = (spy_plane_timers_[team_index(viewer_team)] > 0.0f);

    // Friendly positions always shown
    for (const auto& [pid, rec] : players_) {
        if (!rec.alive) {
            continue;
        }
        const auto pit = player_positions.find(pid);
        if (pit == player_positions.end()) {
            continue;
        }
        if (rec.team == viewer_team) {
            snap.blips.push_back({pid, rec.team, pit->second, true, false});
        } else if (snap.spy_plane_active) {
            snap.blips.push_back({pid, rec.team, pit->second, false, false});
        }
    }

    // Active unsuppressed enemy gunfire pings
    if (!snap.spy_plane_active) {
        for (const auto& ping : radar_pings_) {
            if (ping.team != viewer_team) {
                snap.blips.push_back({ping.source_peer_id, ping.team, ping.position, false, true});
            }
        }
    }

    return snap;
}

std::uint32_t MpMatchManager::team_score(TeamId team) const noexcept {
    if (team == TeamId::None) {
        return 0u;
    }
    return team_scores_[team_index(team)];
}

const MpPlayerRecord* MpMatchManager::get_player(std::uint32_t peer_id) const noexcept {
    const auto it = players_.find(peer_id);
    return it == players_.end() ? nullptr : &it->second;
}

std::size_t MpMatchManager::team_index(TeamId team) noexcept {
    return (team == TeamId::Bravo) ? 1u : 0u;
}

} // namespace eod::server
