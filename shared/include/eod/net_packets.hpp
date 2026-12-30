#pragma once

#include "eod/math_types.hpp"
#include "eod/simulation_constants.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace eod {

enum class PacketType : std::uint8_t {
  Invalid = 0,
  InputFrame = 1,
  PlayerStateSnapshot = 2,
  FireEvent = 3,
  HitConfirm = 4,
  MapHandshake = 5,
  MapHandshakeResult = 6,
  SyntheticEntityState = 7,
};

inline constexpr std::size_t kPacketHeaderSize = 2u;

struct PacketHeader {
  std::uint8_t protocol_version{static_cast<std::uint8_t>(kProtocolVersion)};
  PacketType type{PacketType::Invalid};
};

// Writes/reads a compact 2-byte framing header (protocol version + packet type)
// for ENet multiplexing.
bool write_packet_header(std::uint8_t *out, std::size_t capacity,
                         PacketType type) noexcept;
bool read_packet_header(const std::uint8_t *data, std::size_t size,
                        PacketHeader &out) noexcept;

namespace InputButton {
inline constexpr std::uint32_t kNone = 0u;
inline constexpr std::uint32_t kJump = 1u << 0;
inline constexpr std::uint32_t kCrouch = 1u << 1;
inline constexpr std::uint32_t kSprint = 1u << 2;
inline constexpr std::uint32_t kWalk = 1u << 3;
inline constexpr std::uint32_t kFire = 1u << 4;
inline constexpr std::uint32_t kAds = 1u << 5;
inline constexpr std::uint32_t kReload = 1u << 6;
inline constexpr std::uint32_t kInteract = 1u << 7;
inline constexpr std::uint32_t kLeanLeft = 1u << 8;
inline constexpr std::uint32_t kLeanRight = 1u << 9;
inline constexpr std::uint32_t kTacticalSprint = 1u << 10;
} // namespace InputButton

enum class MovementState : std::uint8_t {
  Idle = 0,
  Walk = 1,
  TacticalWalk = 2,
  Sprint = 3,
  TacticalSprint = 4,
  Crouch = 5,
  Slide = 6,
  Airborne = 7,
  Mantle = 8,
  Vault = 9,
};

enum class PlayerStance : std::uint8_t {
  Standing = 0,
  Crouching = 1,
  Prone = 2,
};

namespace PlayerStateFlag {
inline constexpr std::uint8_t kNone = 0u;
inline constexpr std::uint8_t kGrounded = 1u << 0;
inline constexpr std::uint8_t kAds = 1u << 1;
inline constexpr std::uint8_t kReloading = 1u << 2;
inline constexpr std::uint8_t kAlive = 1u << 3;
} // namespace PlayerStateFlag

namespace HitConfirmFlag {
inline constexpr std::uint8_t kNone = 0u;
inline constexpr std::uint8_t kHeadshot = 1u << 0;
inline constexpr std::uint8_t kKill = 1u << 1;
inline constexpr std::uint8_t kArmorBreak = 1u << 2;
inline constexpr std::uint8_t kWallbang = 1u << 3;
} // namespace HitConfirmFlag

struct InputFrame {
  static constexpr PacketType kPacketType = PacketType::InputFrame;
  static constexpr std::size_t kSerializedSize = 28u;

  std::uint32_t sequence_id{0u};
  float delta{0.0f};
  Vec2 move_axis{};
  float yaw{0.0f};
  float pitch{0.0f};
  std::uint32_t buttons{InputButton::kNone};

  bool has_button(std::uint32_t mask) const noexcept {
    return (buttons & mask) != 0u;
  }
  bool is_finite_and_valid() const noexcept;

  bool serialize(std::uint8_t *out, std::size_t capacity) const noexcept;
  std::array<std::uint8_t, kSerializedSize> to_bytes() const noexcept;
  static bool deserialize(const std::uint8_t *data, std::size_t size,
                          InputFrame &out) noexcept;
};

struct PlayerStateSnapshot {
  static constexpr PacketType kPacketType = PacketType::PlayerStateSnapshot;
  static constexpr std::size_t kSerializedSize = 38u;

  std::uint32_t tick{0u};
  Vec3 position{};
  Vec3 velocity{};
  PlayerStance stance{PlayerStance::Standing};
  std::uint8_t flags{PlayerStateFlag::kGrounded | PlayerStateFlag::kAlive};
  float hp{100.0f};
  float armor{100.0f};

  bool is_grounded() const noexcept {
    return (flags & PlayerStateFlag::kGrounded) != 0u;
  }
  bool is_ads() const noexcept { return (flags & PlayerStateFlag::kAds) != 0u; }
  bool is_alive() const noexcept {
    return (flags & PlayerStateFlag::kAlive) != 0u && hp > 0.0f;
  }
  bool is_finite_and_valid() const noexcept;

  bool serialize(std::uint8_t *out, std::size_t capacity) const noexcept;
  std::array<std::uint8_t, kSerializedSize> to_bytes() const noexcept;
  static bool deserialize(const std::uint8_t *data, std::size_t size,
                          PlayerStateSnapshot &out) noexcept;
};

struct FireEventPacket {
  static constexpr PacketType kPacketType = PacketType::FireEvent;
  static constexpr std::size_t kSerializedSize = 44u;

  std::uint32_t tick{0u};
  std::uint32_t sequence_id{0u};
  std::uint32_t shooter_id{0u};
  std::uint16_t weapon_id{0u};
  std::uint16_t pellet_index{0u};
  Vec3 muzzle_origin{};
  Vec3 aim_direction{0.0f, 0.0f, -1.0f};
  std::uint32_t spread_seed{0u};

  bool is_finite_and_valid() const noexcept;

  bool serialize(std::uint8_t *out, std::size_t capacity) const noexcept;
  std::array<std::uint8_t, kSerializedSize> to_bytes() const noexcept;
  static bool deserialize(const std::uint8_t *data, std::size_t size,
                          FireEventPacket &out) noexcept;
};

struct HitConfirmPacket {
  static constexpr PacketType kPacketType = PacketType::HitConfirm;
  static constexpr std::size_t kSerializedSize = 52u;

  std::uint32_t tick{0u};
  std::uint32_t shooter_id{0u};
  std::uint32_t target_id{0u};
  std::uint16_t weapon_id{0u};
  std::uint8_t hitbox_zone{0u};
  std::uint8_t hit_flags{HitConfirmFlag::kNone};
  float damage_applied{0.0f};
  float remaining_hp{0.0f};
  float remaining_armor{0.0f};
  Vec3 hit_position{};
  Vec3 hit_direction{0.0f, 0.0f, -1.0f};

  bool is_finite_and_valid() const noexcept;

  bool serialize(std::uint8_t *out, std::size_t capacity) const noexcept;
  std::array<std::uint8_t, kSerializedSize> to_bytes() const noexcept;
  static bool deserialize(const std::uint8_t *data, std::size_t size,
                          HitConfirmPacket &out) noexcept;
};

enum class HandshakeRejectReason : std::uint8_t {
  Accepted = 0,
  ProtocolVersionMismatch = 1,
  MapNameMismatch = 2,
  CollisionChecksumMismatch = 3,
  RoomFull = 4,
};

struct MapHandshakePacket {
  static constexpr PacketType kPacketType = PacketType::MapHandshake;
  static constexpr std::size_t kSerializedSize = 48u;
  static constexpr std::size_t kMapNameCapacity = 32u;

  std::uint32_t protocol_version{kProtocolVersion};
  std::uint64_t collision_checksum{0u};
  std::uint32_t map_version{1u};
  std::array<char, kMapNameCapacity> map_name{};

  void set_map_name(std::string_view name) noexcept;
  std::string_view map_name_view() const noexcept;
  bool is_finite_and_valid() const noexcept;

  bool serialize(std::uint8_t *out, std::size_t capacity) const noexcept;
  std::array<std::uint8_t, kSerializedSize> to_bytes() const noexcept;
  static bool deserialize(const std::uint8_t *data, std::size_t size,
                          MapHandshakePacket &out) noexcept;
};

struct HandshakeValidationResult {
  bool accepted{false};
  HandshakeRejectReason reason{HandshakeRejectReason::CollisionChecksumMismatch};
  std::string message{};
};

// Parses the leading 16 hex digits of a SHA-256 hex digest (or a 16-char u64 hex string).
// Returns 0 if malformed or shorter than 16 hex characters.
std::uint64_t parse_checksum_hex_u64(std::string_view hex) noexcept;
std::string format_checksum_hex_u64(std::uint64_t checksum);

HandshakeValidationResult
validate_map_handshake(const MapHandshakePacket &client_pkt,
                       std::string_view server_map_name,
                       std::uint64_t server_collision_checksum,
                       std::uint32_t server_map_version);

enum class EntityKind : std::uint8_t {
  Player = 0,
  TacticalBot = 1,
  MeleeZombieBot = 2,
};

enum class EntityAnimState : std::uint8_t {
  Idle = 0,
  PatrolWalk = 1,
  AlertMove = 2,
  CombatRun = 3,
  CrouchCover = 4,
  Firing = 5,
  MeleeCharge = 6,
  MeleeAttack = 7,
  Dead = 8,
};

namespace SyntheticEntityFlag {
inline constexpr std::uint8_t kNone = 0u;
inline constexpr std::uint8_t kAlive = 1u << 0;
inline constexpr std::uint8_t kFiring = 1u << 1;
inline constexpr std::uint8_t kInCover = 1u << 2;
} // namespace SyntheticEntityFlag

inline constexpr std::uint32_t kBotEntityIdBase = 100000u;

struct SyntheticEntityState {
  static constexpr PacketType kPacketType = PacketType::SyntheticEntityState;
  static constexpr std::size_t kSerializedSize = 24u;

  std::uint32_t entity_id{0u};
  Vec3 position{};
  float yaw{0.0f};
  EntityAnimState anim_state{EntityAnimState::Idle};
  PlayerStance stance{PlayerStance::Standing};
  EntityKind entity_kind{EntityKind::Player};
  std::uint8_t flags{SyntheticEntityFlag::kAlive};

  bool is_alive() const noexcept {
    return (flags & SyntheticEntityFlag::kAlive) != 0u &&
           anim_state != EntityAnimState::Dead;
  }
  bool is_finite_and_valid() const noexcept;

  bool serialize(std::uint8_t *out, std::size_t capacity) const noexcept;
  std::array<std::uint8_t, kSerializedSize> to_bytes() const noexcept;
  static bool deserialize(const std::uint8_t *data, std::size_t size,
                          SyntheticEntityState &out) noexcept;
};

} // namespace eod
