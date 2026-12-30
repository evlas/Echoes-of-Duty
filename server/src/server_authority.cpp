#include "server_authority.hpp"

namespace eod::server {

void ServerAuthority::register_peer(std::uint32_t peer_id, const Vec3& spawn_pos) {
    PeerTrack track{};
    track.character_state = make_initial_character_state(spawn_pos, MovementProfileData::make_tactical_default());
    track.authoritative_state = track.character_state.snapshot;
    peers_[peer_id] = track;
}

void ServerAuthority::remove_peer(std::uint32_t peer_id) {
    peers_.erase(peer_id);
}

MovementValidationResult ServerAuthority::process_input_frame(
    std::uint32_t peer_id,
    const InputFrame& input,
    const PlayerStateSnapshot& claimed_state,
    const MovementProfileData& profile,
    float floor_y
) {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
        MovementValidationResult res{};
        res.valid = false;
        res.reason = MovementRejectReason::NonFiniteInput;
        return res;
    }

    const MovementValidationResult res = validate_movement_transition(
        it->second.authoritative_state,
        claimed_state,
        input,
        profile,
        it->second.authoritative_state.is_grounded(),
        floor_y
    );

    it->second.authoritative_state = res.authoritative_state;
    it->second.character_state.snapshot = res.authoritative_state;
    return res;
}

CharacterValidationResult ServerAuthority::process_character_input(
    std::uint32_t peer_id,
    const InputFrame& input,
    const PlayerStateSnapshot& claimed_snapshot,
    const CharacterEnvQuery& env_query,
    const MovementProfileData& profile
) {
    auto it = peers_.find(peer_id);
    if (it == peers_.end()) {
        CharacterValidationResult res{};
        res.valid = false;
        res.reason = CharacterRejectReason::NonFiniteInput;
        return res;
    }

    const CharacterValidationResult res = validate_character_step(
        it->second.character_state,
        claimed_snapshot,
        input,
        env_query,
        profile
    );

    it->second.character_state = res.authoritative_state;
    it->second.authoritative_state = res.authoritative_state.snapshot;
    return res;
}

ShotResolutionResult ServerAuthority::process_fire_event(
    const FireEventPacket& packet,
    const WeaponDataConfig& weapon,
    const MovementProfileData& profile,
    std::uint32_t target_id,
    float target_yaw_rad
) {
    auto shooter_it = peers_.find(packet.shooter_id);
    auto target_it = peers_.find(target_id);
    if (shooter_it == peers_.end() || target_it == peers_.end()) {
        ShotResolutionResult res{};
        res.fire_valid = false;
        res.reject_reason = FireRejectReason::NonFinitePacket;
        return res;
    }

    const ShotResolutionResult res = resolve_deterministic_shot(
        packet,
        shooter_it->second.authoritative_state,
        shooter_it->second.last_fire_tick,
        shooter_it->second.has_fired,
        weapon,
        profile,
        target_id,
        target_it->second.authoritative_state,
        target_yaw_rad
    );

    if (res.fire_valid) {
        shooter_it->second.last_fire_tick = packet.tick;
        shooter_it->second.has_fired = true;
    }

    if (res.target_hit) {
        target_it->second.authoritative_state.hp = res.hit_confirm.remaining_hp;
        target_it->second.authoritative_state.armor = res.hit_confirm.remaining_armor;
        if ((res.hit_confirm.hit_flags & HitConfirmFlag::kKill) != 0u) {
            target_it->second.authoritative_state.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kAlive);
        }
    }

    return res;
}

ShotResolutionResult ServerAuthority::process_fire_event_with_rewind(
    const FireEventPacket& packet,
    std::uint32_t current_tick,
    const LagCompensationHistory& history,
    const WeaponDataConfig& weapon,
    const MovementProfileData& profile,
    std::uint32_t target_id
) {
    auto target_it = peers_.find(target_id);
    if (target_it == peers_.end()) {
        ShotResolutionResult res{};
        res.fire_valid = false;
        res.reject_reason = FireRejectReason::NonFinitePacket;
        return res;
    }

    // Save present state before temporary rewind.
    const Vec3 saved_pos = target_it->second.authoritative_state.position;
    const PlayerStance saved_stance = target_it->second.authoritative_state.stance;
    const std::uint8_t saved_flags = target_it->second.authoritative_state.flags;

    HitboxHistorySample rewound{};
    float eval_yaw = 0.0f;
    if (history.sample_at_tick(target_id, packet.tick, current_tick, rewound)) {
        target_it->second.authoritative_state.position = rewound.position;
        target_it->second.authoritative_state.stance = rewound.stance;
        if (rewound.alive) {
            target_it->second.authoritative_state.flags |= PlayerStateFlag::kAlive;
        } else {
            target_it->second.authoritative_state.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kAlive);
        }
        eval_yaw = rewound.yaw_rad;
    }

    const ShotResolutionResult res = process_fire_event(packet, weapon, profile, target_id, eval_yaw);

    // Strictly restore present spatial state while keeping authoritative HP/armor/kill changes.
    target_it->second.authoritative_state.position = saved_pos;
    target_it->second.authoritative_state.stance = saved_stance;
    if (res.target_hit && (res.hit_confirm.hit_flags & HitConfirmFlag::kKill) != 0u) {
        target_it->second.authoritative_state.flags = static_cast<std::uint8_t>(saved_flags & (~PlayerStateFlag::kAlive));
    } else {
        target_it->second.authoritative_state.flags = saved_flags;
    }
    target_it->second.character_state.snapshot.position = saved_pos;
    target_it->second.character_state.snapshot.stance = saved_stance;
    target_it->second.character_state.snapshot.hp = target_it->second.authoritative_state.hp;
    target_it->second.character_state.snapshot.armor = target_it->second.authoritative_state.armor;
    target_it->second.character_state.snapshot.flags = target_it->second.authoritative_state.flags;

    return res;
}

HitConfirmPacket ServerAuthority::apply_authoritative_hit(
    std::uint32_t shooter_id,
    std::uint32_t target_id,
    const WeaponDataConfig& weapon,
    HitboxZone hitbox_zone,
    float total_distance_m,
    float wallbang_damage_ratio,
    const Vec3& hit_position,
    const Vec3& hit_direction,
    std::uint32_t tick,
    bool is_wallbang
) {
    HitConfirmPacket pkt{};
    pkt.tick = tick;
    pkt.shooter_id = shooter_id;
    pkt.target_id = target_id;
    pkt.weapon_id = weapon.weapon_id;
    pkt.hitbox_zone = static_cast<std::uint8_t>(hitbox_zone);
    pkt.hit_position = hit_position;
    pkt.hit_direction = hit_direction.normalized_or_zero();

    auto target_it = peers_.find(target_id);
    if (target_it == peers_.end() || !target_it->second.authoritative_state.is_alive()) {
        return pkt;
    }

    const DamageCalculationResult dmg = compute_hybrid_hit_damage(
        weapon,
        hitbox_zone,
        total_distance_m,
        wallbang_damage_ratio,
        target_it->second.authoritative_state.hp,
        target_it->second.authoritative_state.armor
    );

    target_it->second.authoritative_state.hp = dmg.new_hp;
    target_it->second.authoritative_state.armor = dmg.new_armor;
    target_it->second.character_state.snapshot.hp = dmg.new_hp;
    target_it->second.character_state.snapshot.armor = dmg.new_armor;

    pkt.hit_flags = HitConfirmFlag::kNone;
    if (hitbox_zone == HitboxZone::Head) {
        pkt.hit_flags |= HitConfirmFlag::kHeadshot;
    }
    if (dmg.armor_broken) {
        pkt.hit_flags |= HitConfirmFlag::kArmorBreak;
    }
    if (is_wallbang) {
        pkt.hit_flags |= HitConfirmFlag::kWallbang;
    }
    if (dmg.killed) {
        pkt.hit_flags |= HitConfirmFlag::kKill;
        target_it->second.authoritative_state.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kAlive);
        target_it->second.character_state.snapshot.flags &= static_cast<std::uint8_t>(~PlayerStateFlag::kAlive);
    }

    pkt.damage_applied = dmg.hp_damage;
    pkt.remaining_hp = dmg.new_hp;
    pkt.remaining_armor = dmg.new_armor;
    return pkt;
}

const PeerTrack* ServerAuthority::get_peer(std::uint32_t peer_id) const noexcept {
    const auto it = peers_.find(peer_id);
    return it == peers_.end() ? nullptr : &it->second;
}

} // namespace eod::server
