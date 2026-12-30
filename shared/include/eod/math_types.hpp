#pragma once

#include <cmath>
#include <cstdint>

namespace eod {

struct Vec2 {
    float x{0.0f};
    float y{0.0f};

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) noexcept : x(x_), y(y_) {}

    constexpr Vec2 operator+(const Vec2& rhs) const noexcept { return {x + rhs.x, y + rhs.y}; }
    constexpr Vec2 operator-(const Vec2& rhs) const noexcept { return {x - rhs.x, y - rhs.y}; }
    constexpr Vec2 operator*(float s) const noexcept { return {x * s, y * s}; }

    constexpr float dot(const Vec2& rhs) const noexcept { return x * rhs.x + y * rhs.y; }
    constexpr float length_sq() const noexcept { return dot(*this); }
    float length() const noexcept { return std::sqrt(length_sq()); }
    bool is_finite() const noexcept { return std::isfinite(x) && std::isfinite(y); }

    Vec2 clamped_unit() const noexcept {
        const float len_sq = length_sq();
        if (len_sq > 1.0f) {
            const float inv = 1.0f / std::sqrt(len_sq);
            return {x * inv, y * inv};
        }
        return *this;
    }
};

struct Vec3 {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};

    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) noexcept : x(x_), y(y_), z(z_) {}

    constexpr Vec3 operator+(const Vec3& rhs) const noexcept { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    constexpr Vec3 operator-(const Vec3& rhs) const noexcept { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    constexpr Vec3 operator-() const noexcept { return {-x, -y, -z}; }
    constexpr Vec3 operator*(float s) const noexcept { return {x * s, y * s, z * s}; }
    constexpr Vec3& operator+=(const Vec3& rhs) noexcept {
        x += rhs.x;
        y += rhs.y;
        z += rhs.z;
        return *this;
    }
    constexpr Vec3& operator-=(const Vec3& rhs) noexcept {
        x -= rhs.x;
        y -= rhs.y;
        z -= rhs.z;
        return *this;
    }
    constexpr Vec3& operator*=(float s) noexcept {
        x *= s;
        y *= s;
        z *= s;
        return *this;
    }

    constexpr float dot(const Vec3& rhs) const noexcept { return x * rhs.x + y * rhs.y + z * rhs.z; }

    constexpr Vec3 cross(const Vec3& rhs) const noexcept {
        return {
            y * rhs.z - z * rhs.y,
            z * rhs.x - x * rhs.z,
            x * rhs.y - y * rhs.x,
        };
    }

    constexpr float length_sq() const noexcept { return dot(*this); }
    float length() const noexcept { return std::sqrt(length_sq()); }
    bool is_finite() const noexcept { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }

    Vec3 normalized_or_zero() const noexcept {
        const float len_sq = length_sq();
        if (len_sq <= 1e-12f || !std::isfinite(len_sq)) {
            return {0.0f, 0.0f, 0.0f};
        }
        const float inv = 1.0f / std::sqrt(len_sq);
        return {x * inv, y * inv, z * inv};
    }
};

struct Ray {
    Vec3 origin{};
    Vec3 direction{0.0f, 0.0f, -1.0f};
};

constexpr float clamp_f(float v, float lo, float hi) noexcept {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

constexpr float lerp_f(float a, float b, float t) noexcept {
    return a + (b - a) * t;
}

constexpr Vec3 lerp_v3(const Vec3& a, const Vec3& b, float t) noexcept {
    return {lerp_f(a.x, b.x, t), lerp_f(a.y, b.y, t), lerp_f(a.z, b.z, t)};
}

// Rotates a local vector around the +Y axis by yaw radians (Godot right-handed Y-up convention).
inline Vec3 rotate_y(const Vec3& v, float yaw_rad) noexcept {
    const float c = std::cos(yaw_rad);
    const float s = std::sin(yaw_rad);
    return {
        v.x * c + v.z * s,
        v.y,
        -v.x * s + v.z * c,
    };
}

// Deterministic SplitMix32 PRNG (identical output on all platforms and compilers).
class DeterministicRng {
public:
    explicit constexpr DeterministicRng(std::uint32_t seed) noexcept : state_(seed) {}

    constexpr std::uint32_t next_u32() noexcept {
        std::uint32_t z = (state_ += 0x9E3779B9u);
        z = (z ^ (z >> 16u)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13u)) * 0xC2B2AE35u;
        return z ^ (z >> 16u);
    }

    // Returns deterministic float in [0.0f, 1.0f).
    constexpr float next_unit_float() noexcept {
        constexpr float kInv2Pow24 = 1.0f / 16777216.0f;
        return static_cast<float>(next_u32() >> 8u) * kInv2Pow24;
    }

private:
    std::uint32_t state_{0u};
};

} // namespace eod
