#include "room_manager.hpp"

#include <algorithm>
#include <cctype>

namespace eod::server {

bool MatchRoomManager::is_valid_map_name(const std::string& map_name) noexcept {
    if (map_name.empty()) {
        return false;
    }
    // Disallow traversal or absolute paths so rooms only load collision maps inside server/maps/.
    for (const char ch : map_name) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (!std::isalnum(c) && ch != '_' && ch != '-') {
            return false;
        }
    }
    return true;
}

bool MatchRoomManager::create_room(const std::string& room_id, const std::string& map_name, std::uint32_t max_players) {
    if (room_id.empty() || !is_valid_map_name(map_name) || max_players == 0u) {
        return false;
    }
    if (rooms_.find(room_id) != rooms_.end()) {
        return false;
    }

    MatchRoom room{};
    room.room_id = room_id;
    room.map_name = map_name;
    room.map_scene_path = "res://maps/" + map_name + "/" + map_name + ".tscn";
    room.max_players = max_players;
    rooms_.emplace(room_id, std::move(room));
    return true;
}

bool MatchRoomManager::set_room_map_checksum(const std::string& room_id, std::uint64_t collision_checksum, std::uint32_t map_version) noexcept {
    MatchRoom* room = get_room(room_id);
    if (!room) {
        return false;
    }
    room->collision_checksum = collision_checksum;
    room->map_version = map_version;
    return true;
}

HandshakeValidationResult MatchRoomManager::validate_peer_handshake(const std::string& room_id, const MapHandshakePacket& client_pkt) const {
    const MatchRoom* room = get_room(room_id);
    if (!room) {
        HandshakeValidationResult res{};
        res.accepted = false;
        res.reason = HandshakeRejectReason::MapNameMismatch;
        res.message = "Connection rejected: target room '" + room_id + "' does not exist.";
        return res;
    }

    const HandshakeValidationResult map_check = validate_map_handshake(
        client_pkt,
        room->map_name,
        room->collision_checksum,
        room->map_version
    );
    if (!map_check.accepted) {
        return map_check;
    }

    if (room->peers.size() >= room->max_players) {
        HandshakeValidationResult full_res{};
        full_res.accepted = false;
        full_res.reason = HandshakeRejectReason::RoomFull;
        full_res.message = "Connection rejected: room '" + room_id + "' is full (" +
                           std::to_string(room->peers.size()) + "/" + std::to_string(room->max_players) + ").";
        return full_res;
    }
    return map_check;
}

bool MatchRoomManager::destroy_room(const std::string& room_id) {
    const auto it = rooms_.find(room_id);
    if (it == rooms_.end()) {
        return false;
    }
    for (const std::uint32_t pid : it->second.peers) {
        peer_to_room_.erase(pid);
    }
    rooms_.erase(it);
    return true;
}

bool MatchRoomManager::join_room(const std::string& room_id, std::uint32_t peer_id, const Vec3& spawn_pos) {
    const auto it = rooms_.find(room_id);
    if (it == rooms_.end()) {
        return false;
    }
    MatchRoom& room = it->second;
    if (room.peers.size() >= room.max_players) {
        return false;
    }

    leave_room(peer_id);
    room.peers.push_back(peer_id);
    room.authority.register_peer(peer_id, spawn_pos);
    room.history.record_tick(peer_id, room.current_tick, spawn_pos, 0.0f, PlayerStance::Standing, true);
    peer_to_room_[peer_id] = room_id;
    return true;
}

void MatchRoomManager::leave_room(std::uint32_t peer_id) {
    const auto map_it = peer_to_room_.find(peer_id);
    if (map_it == peer_to_room_.end()) {
        return;
    }
    const auto room_it = rooms_.find(map_it->second);
    if (room_it != rooms_.end()) {
        MatchRoom& room = room_it->second;
        room.authority.remove_peer(peer_id);
        room.history.remove_peer(peer_id);
        room.peers.erase(std::remove(room.peers.begin(), room.peers.end(), peer_id), room.peers.end());
    }
    peer_to_room_.erase(map_it);
}

MatchRoom* MatchRoomManager::get_room(const std::string& room_id) noexcept {
    const auto it = rooms_.find(room_id);
    return it == rooms_.end() ? nullptr : &it->second;
}

const MatchRoom* MatchRoomManager::get_room(const std::string& room_id) const noexcept {
    const auto it = rooms_.find(room_id);
    return it == rooms_.end() ? nullptr : &it->second;
}

MatchRoom* MatchRoomManager::find_peer_room(std::uint32_t peer_id) noexcept {
    const auto map_it = peer_to_room_.find(peer_id);
    if (map_it == peer_to_room_.end()) {
        return nullptr;
    }
    return get_room(map_it->second);
}

} // namespace eod::server
