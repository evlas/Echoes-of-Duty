#pragma once

#include "eod/shared.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace eod::client {

struct PredictedFrame {
    InputFrame input{};
    PlayerStateSnapshot state{};
};

// Fixed-capacity, allocation-free circular buffer for Client-Side Prediction & Server Reconciliation.
class ClientPredictionBuffer {
public:
    static constexpr std::size_t kCapacity = 128u;

    ClientPredictionBuffer() noexcept = default;

    void reset(const PlayerStateSnapshot& initial_state) noexcept;

    // Executes one local predicted step and stores it in the circular buffer.
    PlayerStateSnapshot predict_step(
        const InputFrame& input,
        const MovementProfileData& profile,
        float floor_y = 0.0f
    ) noexcept;

    // Reconciles local predicted state against an authoritative server snapshot.
    // If error exceeds tolerance, rewinds and replays all unacked inputs deterministically.
    // Returns true if a correction/replay occurred.
    bool reconcile(
        std::uint32_t acked_sequence_id,
        const PlayerStateSnapshot& authoritative_state,
        const MovementProfileData& profile,
        float floor_y = 0.0f
    ) noexcept;

    const PlayerStateSnapshot& current_state() const noexcept { return current_state_; }
    std::size_t pending_count() const noexcept { return count_; }
    std::size_t capacity() const noexcept { return kCapacity; }
    std::uint32_t last_sequence_id() const noexcept;

private:
    std::array<PredictedFrame, kCapacity> ring_{};
    std::size_t head_{0u};
    std::size_t count_{0u};
    PlayerStateSnapshot current_state_{};
};

struct PredictedCharacterFrame {
    InputFrame input{};
    CharacterEnvQuery env{};
    CharacterKinematicsState state{};
};

// Fixed-capacity circular buffer for full CharacterController prediction & reconciliation.
class CharacterPredictionBuffer {
public:
    static constexpr std::size_t kCapacity = 128u;

    CharacterPredictionBuffer() noexcept = default;

    void reset(const CharacterKinematicsState& initial_state) noexcept;

    CharacterStepResult predict_step(
        const InputFrame& input,
        const CharacterEnvQuery& env,
        const MovementProfileData& profile
    ) noexcept;

    // Reconciles against an authoritative server state snapshot; replays pending inputs on mismatch.
    bool reconcile(
        std::uint32_t acked_sequence_id,
        const CharacterKinematicsState& authoritative_state,
        const MovementProfileData& profile
    ) noexcept;

    const CharacterKinematicsState& current_state() const noexcept { return current_state_; }
    std::size_t pending_count() const noexcept { return count_; }
    std::size_t capacity() const noexcept { return kCapacity; }
    std::uint32_t last_sequence_id() const noexcept;

private:
    std::array<PredictedCharacterFrame, kCapacity> ring_{};
    std::size_t head_{0u};
    std::size_t count_{0u};
    CharacterKinematicsState current_state_{};
};

} // namespace eod::client
