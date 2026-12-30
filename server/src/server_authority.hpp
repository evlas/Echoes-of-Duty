#pragma once

#include "eod/shared.hpp"
#include "lag_compensation.hpp"

#include <cstdint>
#include <unordered_map>

namespace eod::server {

struct PeerTrack {
    PlayerStateSnapshot authoritative_state{};
    CharacterKinematicsState character_state{};
    std::uint32_t last_fire_tick{0u};
    bool has_fired{false};
};

// Pure C++20 authoritative server state validator built on eod::shared_core.
class ServerAuthority {
public:
    ServerAuthority() = default;

    void register_peer(std::uint32_t peer_id, const Vec3& spawn_pos);
    void remove_peer(std::uint32_t peer_id);

    MovementValidationResult process_input_frame(
        std::uint32_t peer_id,
        const InputFrame& input,
        const PlayerStateSnapshot& claimed_state,
        const MovementProfileData& profile,
        float floor_y = 0.0f
    );

    // Executes the exact same shared step_character_controller() logic via validate_character_step()
    // to validate Walk, Sprint, Tactical Sprint, Crouch, Slide, Coyote Jump, Air-Strafe, and Mantle/Vault.
    CharacterValidationResult process_character_input(
        std::uint32_t peer_id,
        const InputFrame& input,
        const PlayerStateSnapshot& claimed_snapshot,
        const CharacterEnvQuery& env_query,
        const MovementProfileData& profile
    );

    ShotResolutionResult process_fire_event(
        const FireEventPacket& packet,
        const WeaponDataConfig& weapon,
        const MovementProfileData& profile,
        std::uint32_t target_id,
        float target_yaw_rad
    );

    // Lag-compensated shot validation: temporarily rewinds target hitboxes to packet.tick
    // (clamped to ~200 ms), executes shared ballistic validation, applies damage in present
    // time, and strictly restores the target's current position/stance.
    ShotResolutionResult process_fire_event_with_rewind(
        const FireEventPacket& packet,
        std::uint32_t current_tick,
        const LagCompensationHistory& history,
        const WeaponDataConfig& weapon,
        const MovementProfileData& profile,
        std::uint32_t target_id
    );

    // Allocation-free hybrid ballistics (hitscan under threshold + physical bullet drop beyond).
    template <typename SegmentQueryFn>
    HybridFireSummary fire_authoritative_hybrid(
        std::uint32_t shooter_id,
        std::uint32_t shot_tick,
        const WeaponDataConfig& weapon,
        const Vec3& muzzle_origin,
        const Vec3& direction,
        SegmentQueryFn&& query_segment
    ) noexcept {
        return ballistic_pool_.fire_hybrid_shot(
            shooter_id, shot_tick, weapon, muzzle_origin, direction, std::forward<SegmentQueryFn>(query_segment)
        );
    }

    template <typename SegmentQueryFn, typename HitCallbackFn>
    void tick_authoritative_ballistics(
        float dt,
        SegmentQueryFn&& query_segment,
        HitCallbackFn&& on_hit
    ) noexcept {
        ballistic_pool_.step_active_projectiles(
            dt, std::forward<SegmentQueryFn>(query_segment), std::forward<HitCallbackFn>(on_hit)
        );
    }

    std::size_t active_projectile_count() const noexcept { return ballistic_pool_.active_count(); }

    // Computes authoritative multi-zone damage, updates target HP/armor/alive state,
    // and returns a populated HitConfirmPacket (normal, headshot, kill, wallbang, hit direction).
    HitConfirmPacket apply_authoritative_hit(
        std::uint32_t shooter_id,
        std::uint32_t target_id,
        const WeaponDataConfig& weapon,
        HitboxZone hitbox_zone,
        float total_distance_m,
        float wallbang_damage_ratio,
        const Vec3& hit_position,
        const Vec3& hit_direction,
        std::uint32_t tick,
        bool is_wallbang = false
    );

    const PeerTrack* get_peer(std::uint32_t peer_id) const noexcept;

private:
    std::unordered_map<std::uint32_t, PeerTrack> peers_{};
    HybridBallisticPool ballistic_pool_{};
};

} // namespace eod::server
