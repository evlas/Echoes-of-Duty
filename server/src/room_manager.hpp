#pragma once

#include "lag_compensation.hpp"
#include "server_authority.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace eod::server {

struct MatchRoom {
    std::string room_id{};
    std::string map_name{};
    std::string map_scene_path{};
    std::uint64_t collision_checksum{0u};
    std::uint32_t map_version{1u};
    std::uint32_t max_players{16u};
    std::uint32_t current_tick{0u};
    ServerAuthority authority{};
    LagCompensationHistory history{};
    std::vector<std::uint32_t> peers{};
};

// Manages isolated headless match rooms loading collision-only maps strictly from server/maps/.
class MatchRoomManager {
public:
    MatchRoomManager() = default;

    static bool is_valid_map_name(const std::string& map_name) noexcept;

    bool create_room(const std::string& room_id, const std::string& map_name, std::uint32_t max_players = 16u);
    bool set_room_map_checksum(const std::string& room_id, std::uint64_t collision_checksum, std::uint32_t map_version = 1u) noexcept;
    HandshakeValidationResult validate_peer_handshake(const std::string& room_id, const MapHandshakePacket& client_pkt) const;
    bool destroy_room(const std::string& room_id);

    bool join_room(const std::string& room_id, std::uint32_t peer_id, const Vec3& spawn_pos);
    void leave_room(std::uint32_t peer_id);

    MatchRoom* get_room(const std::string& room_id) noexcept;
    const MatchRoom* get_room(const std::string& room_id) const noexcept;
    MatchRoom* find_peer_room(std::uint32_t peer_id) noexcept;

    std::size_t room_count() const noexcept { return rooms_.size(); }

private:
    std::unordered_map<std::string, MatchRoom> rooms_{};
    std::unordered_map<std::uint32_t, std::string> peer_to_room_{};
};

} // namespace eod::server
