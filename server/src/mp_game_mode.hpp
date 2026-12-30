#pragma once

#include "eod/gunsmith.hpp"
#include "eod/math_types.hpp"
#include "eod/simulation_constants.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace eod::server {

enum class MpGameModeType : std::uint8_t {
    TeamDeathmatch = 0,
    Domination = 1,
    Hardpoint = 2,
};

enum class TeamId : std::uint8_t {
    None = 0,
    Alpha = 1,
    Bravo = 2,
};

enum class ScorestreakType : std::uint8_t {
    SpyPlane = 0,
    CounterSpyPlane = 1,
    ArtilleryStrike = 2,
};

struct ScorestreakSpec {
    ScorestreakType type{ScorestreakType::SpyPlane};
    std::uint32_t cost{1000u};
    float duration_sec{30.0f};
    float cooldown_sec{90.0f};
};

struct ObjectivePointState {
    std::string id{};
    Vec3 position{};
    float radius_m{4.5f};
    TeamId owner{TeamId::None};
    TeamId capturing_team{TeamId::None};
    float capture_progress{0.0f};
    bool contested{false};
    bool active{true};
};

struct RadarPing {
    std::uint32_t source_peer_id{0u};
    TeamId team{TeamId::None};
    Vec3 position{};
    float remaining_sec{0.0f};
    bool is_gunfire{true};
};

struct ArtilleryHit {
    std::uint32_t target_peer_id{0u};
    float damage{0.0f};
};

struct MinimapBlip {
    std::uint32_t peer_id{0u};
    TeamId team{TeamId::None};
    Vec3 position{};
    bool is_friendly{false};
    bool is_gunfire_ping{false};
};

struct MinimapSnapshot {
    bool jammed{false};
    bool spy_plane_active{false};
    std::vector<MinimapBlip> blips{};
};

struct MpPlayerRecord {
    std::uint32_t peer_id{0u};
    TeamId team{TeamId::Alpha};
    float hp{kBocwMaxHp};
    float time_since_damaged_sec{0.0f};
    bool alive{true};
    std::uint32_t kills{0u};
    std::uint32_t deaths{0u};
    std::uint32_t current_killstreak{0u};
    std::uint32_t persistent_score{0u}; // Never resets on death (BOCW rule)
    std::array<float, 3> streak_cooldowns{};
    std::array<std::uint32_t, 3> next_unlock_scores{1000u, 1200u, 2400u};
    GunsmithLoadout loadout{};
};

ScorestreakSpec get_scorestreak_spec(ScorestreakType type) noexcept;

// Server-authoritative BOCW-style Multiplayer manager (150 HP, TDM / Domination / Hardpoint,
// persistent Scorestreaks, Gunsmith suppression integration, and team-filtered mini-map radar).
class MpMatchManager {
public:
    explicit MpMatchManager(MpGameModeType mode = MpGameModeType::Domination);

    void set_objectives(std::vector<ObjectivePointState> objectives);
    void register_player(std::uint32_t peer_id, TeamId team = TeamId::None);
    void remove_player(std::uint32_t peer_id);

    WeaponDataConfig set_player_loadout(std::uint32_t peer_id, const GunsmithLoadout& loadout);

    void on_player_damaged(std::uint32_t peer_id, float damage) noexcept;
    void on_player_killed(std::uint32_t killer_id, std::uint32_t victim_id);
    void on_player_respawned(std::uint32_t peer_id) noexcept;
    void on_player_fired(std::uint32_t shooter_id, const Vec3& position);

    bool can_activate_scorestreak(std::uint32_t peer_id, ScorestreakType streak) const noexcept;
    std::vector<ArtilleryHit> activate_scorestreak(
        std::uint32_t peer_id,
        ScorestreakType streak,
        const Vec3& target_pos,
        const std::unordered_map<std::uint32_t, Vec3>& player_positions
    );

    void step(float dt, const std::unordered_map<std::uint32_t, Vec3>& player_positions);

    MinimapSnapshot build_minimap_blips_for_team(
        TeamId viewer_team,
        const std::unordered_map<std::uint32_t, Vec3>& player_positions
    ) const;

    MpGameModeType mode() const noexcept { return mode_; }
    std::uint32_t team_score(TeamId team) const noexcept;
    std::uint32_t score_limit() const noexcept { return score_limit_; }
    float match_time_remaining_sec() const noexcept { return match_time_remaining_sec_; }
    bool is_match_over() const noexcept { return match_over_; }
    TeamId winning_team() const noexcept { return winning_team_; }
    std::size_t active_hardpoint_index() const noexcept { return active_hardpoint_idx_; }
    const std::vector<ObjectivePointState>& objectives() const noexcept { return objectives_; }
    const std::vector<RadarPing>& radar_pings() const noexcept { return radar_pings_; }
    const MpPlayerRecord* get_player(std::uint32_t peer_id) const noexcept;

private:
    static std::size_t team_index(TeamId team) noexcept;
    void update_domination(float dt, const std::unordered_map<std::uint32_t, Vec3>& player_positions);
    void update_hardpoint(float dt, const std::unordered_map<std::uint32_t, Vec3>& player_positions);
    void check_victory() noexcept;

    MpGameModeType mode_{MpGameModeType::Domination};
    std::uint32_t score_limit_{200u};
    float match_time_remaining_sec_{600.0f};
    bool match_over_{false};
    TeamId winning_team_{TeamId::None};

    std::array<std::uint32_t, 2> team_scores_{0u, 0u};
    std::array<float, 2> spy_plane_timers_{0.0f, 0.0f};
    std::array<float, 2> counter_spy_timers_{0.0f, 0.0f};

    std::vector<ObjectivePointState> objectives_{};
    float domination_tick_timer_{0.0f};
    std::size_t active_hardpoint_idx_{0u};
    float hardpoint_rotate_timer_{60.0f};
    float hardpoint_score_timer_{0.0f};

    std::vector<RadarPing> radar_pings_{};
    std::unordered_map<std::uint32_t, MpPlayerRecord> players_{};
};

} // namespace eod::server
