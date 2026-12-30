#include "eod/net_packets.hpp"

#include "eod/simulation_constants.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace eod {

namespace {

inline void write_u8(std::uint8_t* out, std::size_t& offset, std::uint8_t value) noexcept {
    out[offset++] = value;
}

inline void write_u16_le(std::uint8_t* out, std::size_t& offset, std::uint16_t value) noexcept {
    out[offset++] = static_cast<std::uint8_t>(value & 0xFFu);
    out[offset++] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
}

inline void write_u32_le(std::uint8_t* out, std::size_t& offset, std::uint32_t value) noexcept {
    out[offset++] = static_cast<std::uint8_t>(value & 0xFFu);
    out[offset++] = static_cast<std::uint8_t>((value >> 8u) & 0xFFu);
    out[offset++] = static_cast<std::uint8_t>((value >> 16u) & 0xFFu);
    out[offset++] = static_cast<std::uint8_t>((value >> 24u) & 0xFFu);
}

inline void write_u64_le(std::uint8_t* out, std::size_t& offset, std::uint64_t value) noexcept {
    for (std::uint32_t i = 0u; i < 8u; ++i) {
        out[offset++] = static_cast<std::uint8_t>((value >> (i * 8u)) & 0xFFu);
    }
}

inline void write_f32_le(std::uint8_t* out, std::size_t& offset, float value) noexcept {
    write_u32_le(out, offset, std::bit_cast<std::uint32_t>(value));
}

inline std::uint8_t read_u8(const std::uint8_t* data, std::size_t& offset) noexcept {
    return data[offset++];
}

inline std::uint16_t read_u16_le(const std::uint8_t* data, std::size_t& offset) noexcept {
    const std::uint16_t b0 = static_cast<std::uint16_t>(data[offset++]);
    const std::uint16_t b1 = static_cast<std::uint16_t>(data[offset++]);
    return static_cast<std::uint16_t>(b0 | (b1 << 8u));
}

inline std::uint32_t read_u32_le(const std::uint8_t* data, std::size_t& offset) noexcept {
    const std::uint32_t b0 = static_cast<std::uint32_t>(data[offset++]);
    const std::uint32_t b1 = static_cast<std::uint32_t>(data[offset++]);
    const std::uint32_t b2 = static_cast<std::uint32_t>(data[offset++]);
    const std::uint32_t b3 = static_cast<std::uint32_t>(data[offset++]);
    return b0 | (b1 << 8u) | (b2 << 16u) | (b3 << 24u);
}

inline std::uint64_t read_u64_le(const std::uint8_t* data, std::size_t& offset) noexcept {
    std::uint64_t result = 0u;
    for (std::uint32_t i = 0u; i < 8u; ++i) {
        result |= static_cast<std::uint64_t>(data[offset++]) << (i * 8u);
    }
    return result;
}

inline float read_f32_le(const std::uint8_t* data, std::size_t& offset) noexcept {
    return std::bit_cast<float>(read_u32_le(data, offset));
}

inline bool is_valid_stance(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(PlayerStance::Prone);
}

inline bool is_valid_packet_type(std::uint8_t value) noexcept {
    return value >= static_cast<std::uint8_t>(PacketType::InputFrame) &&
           value <= static_cast<std::uint8_t>(PacketType::SyntheticEntityState);
}

inline bool is_valid_entity_kind(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(EntityKind::MeleeZombieBot);
}

inline bool is_valid_entity_anim_state(std::uint8_t value) noexcept {
    return value <= static_cast<std::uint8_t>(EntityAnimState::Dead);
}

inline int hex_nibble(char ch) noexcept {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return 10 + (ch - 'a');
    }
    if (ch >= 'A' && ch <= 'F') {
        return 10 + (ch - 'A');
    }
    return -1;
}

} // namespace

// --- Packet Framing Header ---

bool write_packet_header(std::uint8_t* out, std::size_t capacity, PacketType type) noexcept {
    if (!out || capacity < kPacketHeaderSize || !is_valid_packet_type(static_cast<std::uint8_t>(type))) {
        return false;
    }
    std::size_t offset = 0u;
    write_u8(out, offset, static_cast<std::uint8_t>(kProtocolVersion));
    write_u8(out, offset, static_cast<std::uint8_t>(type));
    return offset == kPacketHeaderSize;
}

bool read_packet_header(const std::uint8_t* data, std::size_t size, PacketHeader& out) noexcept {
    if (!data || size < kPacketHeaderSize) {
        return false;
    }
    std::size_t offset = 0u;
    const std::uint8_t version = read_u8(data, offset);
    const std::uint8_t raw_type = read_u8(data, offset);
    if (version != static_cast<std::uint8_t>(kProtocolVersion) || !is_valid_packet_type(raw_type)) {
        return false;
    }
    out.protocol_version = version;
    out.type = static_cast<PacketType>(raw_type);
    return true;
}

// --- InputFrame ---

bool InputFrame::is_finite_and_valid() const noexcept {
    if (!std::isfinite(delta) || !move_axis.is_finite() || !std::isfinite(yaw) || !std::isfinite(pitch)) {
        return false;
    }
    if (delta < 0.0f || delta > kMaxDeltaTolerance) {
        return false;
    }
    if (std::fabs(move_axis.x) > 1.01f || std::fabs(move_axis.y) > 1.01f) {
        return false;
    }
    if (std::fabs(pitch) > kMaxPitchRad + 0.05f) {
        return false;
    }
    return true;
}

bool InputFrame::serialize(std::uint8_t* out, std::size_t capacity) const noexcept {
    if (!out || capacity < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    write_u32_le(out, offset, sequence_id);
    write_f32_le(out, offset, delta);
    write_f32_le(out, offset, move_axis.x);
    write_f32_le(out, offset, move_axis.y);
    write_f32_le(out, offset, yaw);
    write_f32_le(out, offset, pitch);
    write_u32_le(out, offset, buttons);
    return offset == kSerializedSize;
}

std::array<std::uint8_t, InputFrame::kSerializedSize> InputFrame::to_bytes() const noexcept {
    std::array<std::uint8_t, kSerializedSize> buf{};
    (void)serialize(buf.data(), buf.size());
    return buf;
}

bool InputFrame::deserialize(const std::uint8_t* data, std::size_t size, InputFrame& out) noexcept {
    if (!data || size < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    InputFrame tmp{};
    tmp.sequence_id = read_u32_le(data, offset);
    tmp.delta = read_f32_le(data, offset);
    tmp.move_axis.x = read_f32_le(data, offset);
    tmp.move_axis.y = read_f32_le(data, offset);
    tmp.yaw = read_f32_le(data, offset);
    tmp.pitch = read_f32_le(data, offset);
    tmp.buttons = read_u32_le(data, offset);
    if (!tmp.is_finite_and_valid()) {
        return false;
    }
    out = tmp;
    return true;
}

// --- PlayerStateSnapshot ---

bool PlayerStateSnapshot::is_finite_and_valid() const noexcept {
    return position.is_finite() && velocity.is_finite() && std::isfinite(hp) && std::isfinite(armor) &&
           hp >= 0.0f && armor >= 0.0f && is_valid_stance(static_cast<std::uint8_t>(stance));
}

bool PlayerStateSnapshot::serialize(std::uint8_t* out, std::size_t capacity) const noexcept {
    if (!out || capacity < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    write_u32_le(out, offset, tick);
    write_f32_le(out, offset, position.x);
    write_f32_le(out, offset, position.y);
    write_f32_le(out, offset, position.z);
    write_f32_le(out, offset, velocity.x);
    write_f32_le(out, offset, velocity.y);
    write_f32_le(out, offset, velocity.z);
    write_u8(out, offset, static_cast<std::uint8_t>(stance));
    write_u8(out, offset, flags);
    write_f32_le(out, offset, hp);
    write_f32_le(out, offset, armor);
    return offset == kSerializedSize;
}

std::array<std::uint8_t, PlayerStateSnapshot::kSerializedSize> PlayerStateSnapshot::to_bytes() const noexcept {
    std::array<std::uint8_t, kSerializedSize> buf{};
    (void)serialize(buf.data(), buf.size());
    return buf;
}

bool PlayerStateSnapshot::deserialize(const std::uint8_t* data, std::size_t size, PlayerStateSnapshot& out) noexcept {
    if (!data || size < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    PlayerStateSnapshot tmp{};
    tmp.tick = read_u32_le(data, offset);
    tmp.position.x = read_f32_le(data, offset);
    tmp.position.y = read_f32_le(data, offset);
    tmp.position.z = read_f32_le(data, offset);
    tmp.velocity.x = read_f32_le(data, offset);
    tmp.velocity.y = read_f32_le(data, offset);
    tmp.velocity.z = read_f32_le(data, offset);
    const std::uint8_t raw_stance = read_u8(data, offset);
    if (!is_valid_stance(raw_stance)) {
        return false;
    }
    tmp.stance = static_cast<PlayerStance>(raw_stance);
    tmp.flags = read_u8(data, offset);
    tmp.hp = read_f32_le(data, offset);
    tmp.armor = read_f32_le(data, offset);
    if (!tmp.is_finite_and_valid()) {
        return false;
    }
    out = tmp;
    return true;
}

// --- FireEventPacket ---

bool FireEventPacket::is_finite_and_valid() const noexcept {
    if (!muzzle_origin.is_finite() || !aim_direction.is_finite()) {
        return false;
    }
    const float len_sq = aim_direction.length_sq();
    return len_sq > 1e-6f && std::isfinite(len_sq);
}

bool FireEventPacket::serialize(std::uint8_t* out, std::size_t capacity) const noexcept {
    if (!out || capacity < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    write_u32_le(out, offset, tick);
    write_u32_le(out, offset, sequence_id);
    write_u32_le(out, offset, shooter_id);
    write_u16_le(out, offset, weapon_id);
    write_u16_le(out, offset, pellet_index);
    write_f32_le(out, offset, muzzle_origin.x);
    write_f32_le(out, offset, muzzle_origin.y);
    write_f32_le(out, offset, muzzle_origin.z);
    write_f32_le(out, offset, aim_direction.x);
    write_f32_le(out, offset, aim_direction.y);
    write_f32_le(out, offset, aim_direction.z);
    write_u32_le(out, offset, spread_seed);
    return offset == kSerializedSize;
}

std::array<std::uint8_t, FireEventPacket::kSerializedSize> FireEventPacket::to_bytes() const noexcept {
    std::array<std::uint8_t, kSerializedSize> buf{};
    (void)serialize(buf.data(), buf.size());
    return buf;
}

bool FireEventPacket::deserialize(const std::uint8_t* data, std::size_t size, FireEventPacket& out) noexcept {
    if (!data || size < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    FireEventPacket tmp{};
    tmp.tick = read_u32_le(data, offset);
    tmp.sequence_id = read_u32_le(data, offset);
    tmp.shooter_id = read_u32_le(data, offset);
    tmp.weapon_id = read_u16_le(data, offset);
    tmp.pellet_index = read_u16_le(data, offset);
    tmp.muzzle_origin.x = read_f32_le(data, offset);
    tmp.muzzle_origin.y = read_f32_le(data, offset);
    tmp.muzzle_origin.z = read_f32_le(data, offset);
    tmp.aim_direction.x = read_f32_le(data, offset);
    tmp.aim_direction.y = read_f32_le(data, offset);
    tmp.aim_direction.z = read_f32_le(data, offset);
    tmp.spread_seed = read_u32_le(data, offset);
    if (!tmp.is_finite_and_valid()) {
        return false;
    }
    out = tmp;
    return true;
}

// --- HitConfirmPacket ---

bool HitConfirmPacket::is_finite_and_valid() const noexcept {
    return hit_position.is_finite() && hit_direction.is_finite() && std::isfinite(damage_applied) &&
           std::isfinite(remaining_hp) && std::isfinite(remaining_armor) && damage_applied >= 0.0f &&
           remaining_hp >= 0.0f && remaining_armor >= 0.0f;
}

bool HitConfirmPacket::serialize(std::uint8_t* out, std::size_t capacity) const noexcept {
    if (!out || capacity < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    write_u32_le(out, offset, tick);
    write_u32_le(out, offset, shooter_id);
    write_u32_le(out, offset, target_id);
    write_u16_le(out, offset, weapon_id);
    write_u8(out, offset, hitbox_zone);
    write_u8(out, offset, hit_flags);
    write_f32_le(out, offset, damage_applied);
    write_f32_le(out, offset, remaining_hp);
    write_f32_le(out, offset, remaining_armor);
    write_f32_le(out, offset, hit_position.x);
    write_f32_le(out, offset, hit_position.y);
    write_f32_le(out, offset, hit_position.z);
    write_f32_le(out, offset, hit_direction.x);
    write_f32_le(out, offset, hit_direction.y);
    write_f32_le(out, offset, hit_direction.z);
    return offset == kSerializedSize;
}

std::array<std::uint8_t, HitConfirmPacket::kSerializedSize> HitConfirmPacket::to_bytes() const noexcept {
    std::array<std::uint8_t, kSerializedSize> buf{};
    (void)serialize(buf.data(), buf.size());
    return buf;
}

bool HitConfirmPacket::deserialize(const std::uint8_t* data, std::size_t size, HitConfirmPacket& out) noexcept {
    if (!data || size < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    HitConfirmPacket tmp{};
    tmp.tick = read_u32_le(data, offset);
    tmp.shooter_id = read_u32_le(data, offset);
    tmp.target_id = read_u32_le(data, offset);
    tmp.weapon_id = read_u16_le(data, offset);
    tmp.hitbox_zone = read_u8(data, offset);
    tmp.hit_flags = read_u8(data, offset);
    tmp.damage_applied = read_f32_le(data, offset);
    tmp.remaining_hp = read_f32_le(data, offset);
    tmp.remaining_armor = read_f32_le(data, offset);
    tmp.hit_position.x = read_f32_le(data, offset);
    tmp.hit_position.y = read_f32_le(data, offset);
    tmp.hit_position.z = read_f32_le(data, offset);
    tmp.hit_direction.x = read_f32_le(data, offset);
    tmp.hit_direction.y = read_f32_le(data, offset);
    tmp.hit_direction.z = read_f32_le(data, offset);
    if (!tmp.is_finite_and_valid()) {
        return false;
    }
    out = tmp;
    return true;
}

// --- MapHandshakePacket & Checksum Validation ---

void MapHandshakePacket::set_map_name(std::string_view name) noexcept {
    map_name.fill('\0');
    const std::size_t copy_len = std::min(name.size(), kMapNameCapacity - 1u);
    if (copy_len > 0u) {
        std::memcpy(map_name.data(), name.data(), copy_len);
    }
}

std::string_view MapHandshakePacket::map_name_view() const noexcept {
    std::size_t len = 0u;
    while (len < kMapNameCapacity && map_name[len] != '\0') {
        ++len;
    }
    return std::string_view(map_name.data(), len);
}

bool MapHandshakePacket::is_finite_and_valid() const noexcept {
    const std::string_view name = map_name_view();
    if (name.empty() || protocol_version == 0u || map_version == 0u) {
        return false;
    }
    for (const char ch : name) {
        const bool is_alnum = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
        if (!is_alnum && ch != '_' && ch != '-') {
            return false;
        }
    }
    return true;
}

bool MapHandshakePacket::serialize(std::uint8_t* out, std::size_t capacity) const noexcept {
    if (!out || capacity < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    write_u32_le(out, offset, protocol_version);
    write_u64_le(out, offset, collision_checksum);
    write_u32_le(out, offset, map_version);
    std::memcpy(out + offset, map_name.data(), kMapNameCapacity);
    offset += kMapNameCapacity;
    return offset == kSerializedSize;
}

std::array<std::uint8_t, MapHandshakePacket::kSerializedSize> MapHandshakePacket::to_bytes() const noexcept {
    std::array<std::uint8_t, kSerializedSize> buf{};
    (void)serialize(buf.data(), buf.size());
    return buf;
}

bool MapHandshakePacket::deserialize(const std::uint8_t* data, std::size_t size, MapHandshakePacket& out) noexcept {
    if (!data || size < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    MapHandshakePacket tmp{};
    tmp.protocol_version = read_u32_le(data, offset);
    tmp.collision_checksum = read_u64_le(data, offset);
    tmp.map_version = read_u32_le(data, offset);
    std::memcpy(tmp.map_name.data(), data + offset, kMapNameCapacity);
    offset += kMapNameCapacity;
    if (!tmp.is_finite_and_valid()) {
        return false;
    }
    out = tmp;
    return true;
}

std::uint64_t parse_checksum_hex_u64(std::string_view hex) noexcept {
    if (hex.size() < 16u) {
        return 0u;
    }
    std::uint64_t value = 0u;
    for (std::size_t i = 0u; i < 16u; ++i) {
        const int nibble = hex_nibble(hex[i]);
        if (nibble < 0) {
            return 0u;
        }
        value = (value << 4u) | static_cast<std::uint64_t>(nibble);
    }
    return value;
}

std::string format_checksum_hex_u64(std::uint64_t checksum) {
    char buf[17];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(checksum));
    return std::string(buf);
}

HandshakeValidationResult validate_map_handshake(
    const MapHandshakePacket& client_pkt,
    std::string_view server_map_name,
    std::uint64_t server_collision_checksum,
    std::uint32_t server_map_version
) {
    HandshakeValidationResult res{};
    if (client_pkt.protocol_version != kProtocolVersion) {
        res.accepted = false;
        res.reason = HandshakeRejectReason::ProtocolVersionMismatch;
        res.message = "Connection rejected: protocol version mismatch (expected " +
                      std::to_string(kProtocolVersion) + ", got " +
                      std::to_string(client_pkt.protocol_version) + ").";
        return res;
    }

    const std::string_view client_map = client_pkt.map_name_view();
    if (client_map != server_map_name) {
        res.accepted = false;
        res.reason = HandshakeRejectReason::MapNameMismatch;
        res.message = "Connection rejected: map mismatch (server '" + std::string(server_map_name) +
                      "', client '" + std::string(client_map) + "').";
        return res;
    }

    if (client_pkt.map_version != server_map_version ||
        client_pkt.collision_checksum != server_collision_checksum) {
        res.accepted = false;
        res.reason = HandshakeRejectReason::CollisionChecksumMismatch;
        res.message = "Connection rejected: collision geometry checksum mismatch for map '" +
                      std::string(server_map_name) + "' (expected v" + std::to_string(server_map_version) +
                      " [" + format_checksum_hex_u64(server_collision_checksum) + "], got v" +
                      std::to_string(client_pkt.map_version) + " [" +
                      format_checksum_hex_u64(client_pkt.collision_checksum) + "]).";
        return res;
    }

    res.accepted = true;
    res.reason = HandshakeRejectReason::Accepted;
    res.message = "OK";
    return res;
}

// --- SyntheticEntityState ---

bool SyntheticEntityState::is_finite_and_valid() const noexcept {
    return position.is_finite() && std::isfinite(yaw) &&
           is_valid_entity_anim_state(static_cast<std::uint8_t>(anim_state)) &&
           is_valid_stance(static_cast<std::uint8_t>(stance)) &&
           is_valid_entity_kind(static_cast<std::uint8_t>(entity_kind));
}

bool SyntheticEntityState::serialize(std::uint8_t* out, std::size_t capacity) const noexcept {
    if (!out || capacity < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    write_u32_le(out, offset, entity_id);
    write_f32_le(out, offset, position.x);
    write_f32_le(out, offset, position.y);
    write_f32_le(out, offset, position.z);
    write_f32_le(out, offset, yaw);
    write_u8(out, offset, static_cast<std::uint8_t>(anim_state));
    write_u8(out, offset, static_cast<std::uint8_t>(stance));
    write_u8(out, offset, static_cast<std::uint8_t>(entity_kind));
    write_u8(out, offset, flags);
    return offset == kSerializedSize;
}

std::array<std::uint8_t, SyntheticEntityState::kSerializedSize> SyntheticEntityState::to_bytes() const noexcept {
    std::array<std::uint8_t, kSerializedSize> buf{};
    (void)serialize(buf.data(), buf.size());
    return buf;
}

bool SyntheticEntityState::deserialize(const std::uint8_t* data, std::size_t size, SyntheticEntityState& out) noexcept {
    if (!data || size < kSerializedSize) {
        return false;
    }
    std::size_t offset = 0u;
    SyntheticEntityState tmp{};
    tmp.entity_id = read_u32_le(data, offset);
    tmp.position.x = read_f32_le(data, offset);
    tmp.position.y = read_f32_le(data, offset);
    tmp.position.z = read_f32_le(data, offset);
    tmp.yaw = read_f32_le(data, offset);
    const std::uint8_t raw_anim = read_u8(data, offset);
    const std::uint8_t raw_stance = read_u8(data, offset);
    const std::uint8_t raw_kind = read_u8(data, offset);
    tmp.flags = read_u8(data, offset);
    if (!is_valid_entity_anim_state(raw_anim) || !is_valid_stance(raw_stance) || !is_valid_entity_kind(raw_kind)) {
        return false;
    }
    tmp.anim_state = static_cast<EntityAnimState>(raw_anim);
    tmp.stance = static_cast<PlayerStance>(raw_stance);
    tmp.entity_kind = static_cast<EntityKind>(raw_kind);
    if (!tmp.is_finite_and_valid()) {
        return false;
    }
    out = tmp;
    return true;
}

} // namespace eod
