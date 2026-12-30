#include "client_prediction.hpp"

namespace eod::client {

// --- ClientPredictionBuffer ---

void ClientPredictionBuffer::reset(const PlayerStateSnapshot& initial_state) noexcept {
    current_state_ = initial_state;
    head_ = 0u;
    count_ = 0u;
}

std::uint32_t ClientPredictionBuffer::last_sequence_id() const noexcept {
    if (count_ == 0u) {
        return 0u;
    }
    const std::size_t tail = (head_ + count_ - 1u) % kCapacity;
    return ring_[tail].input.sequence_id;
}

PlayerStateSnapshot ClientPredictionBuffer::predict_step(
    const InputFrame& input,
    const MovementProfileData& profile,
    float floor_y
) noexcept {
    current_state_ = simulate_movement_step(current_state_, input, profile, current_state_.is_grounded(), floor_y);
    if (count_ < kCapacity) {
        ring_[(head_ + count_) % kCapacity] = {input, current_state_};
        ++count_;
    } else {
        ring_[head_] = {input, current_state_};
        head_ = (head_ + 1u) % kCapacity;
    }
    return current_state_;
}

bool ClientPredictionBuffer::reconcile(
    std::uint32_t acked_sequence_id,
    const PlayerStateSnapshot& authoritative_state,
    const MovementProfileData& profile,
    float floor_y
) noexcept {
    bool found = false;
    PlayerStateSnapshot predicted_at_ack{};

    while (count_ > 0u && ring_[head_].input.sequence_id <= acked_sequence_id) {
        if (ring_[head_].input.sequence_id == acked_sequence_id) {
            predicted_at_ack = ring_[head_].state;
            found = true;
        }
        head_ = (head_ + 1u) % kCapacity;
        --count_;
    }

    if (!found) {
        current_state_ = authoritative_state;
        return true;
    }

    const float error_m = (predicted_at_ack.position - authoritative_state.position).length();
    if (error_m <= profile.position_reconciliation_tolerance) {
        return false;
    }

    // Rewind to authoritative server state and deterministically replay all unacked inputs.
    PlayerStateSnapshot replayed = authoritative_state;
    for (std::size_t i = 0u; i < count_; ++i) {
        const std::size_t idx = (head_ + i) % kCapacity;
        replayed = simulate_movement_step(replayed, ring_[idx].input, profile, replayed.is_grounded(), floor_y);
        ring_[idx].state = replayed;
    }
    current_state_ = replayed;
    return true;
}

// --- CharacterPredictionBuffer ---

void CharacterPredictionBuffer::reset(const CharacterKinematicsState& initial_state) noexcept {
    current_state_ = initial_state;
    head_ = 0u;
    count_ = 0u;
}

std::uint32_t CharacterPredictionBuffer::last_sequence_id() const noexcept {
    if (count_ == 0u) {
        return 0u;
    }
    const std::size_t tail = (head_ + count_ - 1u) % kCapacity;
    return ring_[tail].input.sequence_id;
}

CharacterStepResult CharacterPredictionBuffer::predict_step(
    const InputFrame& input,
    const CharacterEnvQuery& env,
    const MovementProfileData& profile
) noexcept {
    const CharacterStepResult res = step_character_controller(current_state_, input, env, profile);
    current_state_ = res.next_state;
    if (count_ < kCapacity) {
        ring_[(head_ + count_) % kCapacity] = {input, env, current_state_};
        ++count_;
    } else {
        ring_[head_] = {input, env, current_state_};
        head_ = (head_ + 1u) % kCapacity;
    }
    return res;
}

bool CharacterPredictionBuffer::reconcile(
    std::uint32_t acked_sequence_id,
    const CharacterKinematicsState& authoritative_state,
    const MovementProfileData& profile
) noexcept {
    bool found = false;
    CharacterKinematicsState predicted_at_ack{};

    while (count_ > 0u && ring_[head_].input.sequence_id <= acked_sequence_id) {
        if (ring_[head_].input.sequence_id == acked_sequence_id) {
            predicted_at_ack = ring_[head_].state;
            found = true;
        }
        head_ = (head_ + 1u) % kCapacity;
        --count_;
    }

    if (!found) {
        current_state_ = authoritative_state;
        return true;
    }

    const float error_m = (predicted_at_ack.snapshot.position - authoritative_state.snapshot.position).length();
    if (error_m <= profile.position_reconciliation_tolerance) {
        return false;
    }

    CharacterKinematicsState replayed = authoritative_state;
    for (std::size_t i = 0u; i < count_; ++i) {
        const std::size_t idx = (head_ + i) % kCapacity;
        const CharacterStepResult step = step_character_controller(replayed, ring_[idx].input, ring_[idx].env, profile);
        replayed = step.next_state;
        ring_[idx].state = replayed;
    }
    current_state_ = replayed;
    return true;
}

} // namespace eod::client
