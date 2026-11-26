// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <cmath>
#include "MathUtils.hpp"

namespace co {

struct Vec2d {
    double x = 0.0;
    double y = 0.0;

    constexpr Vec2d() = default;
    constexpr Vec2d(double x_, double y_) : x(x_), y(y_) {}

    constexpr bool operator==(Vec2d const& o) const noexcept { return x == o.x && y == o.y; }
    constexpr bool operator!=(Vec2d const& o) const noexcept { return !(*this == o); }
};

struct Vec3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    constexpr Vec3d() = default;
    constexpr explicit Vec3d(double v) : x(v), y(v), z(v) {}
    constexpr Vec3d(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}

    constexpr void set(double v) noexcept { x = y = z = v; }
    constexpr void set(double x_, double y_, double z_) noexcept { x = x_; y = y_; z = z_; }
    constexpr void set(Vec3d const& o) noexcept { x = o.x; y = o.y; z = o.z; }

    constexpr Vec3d& add(Vec3d const& o) noexcept { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr Vec3d& add(double dx, double dy, double dz) noexcept { x += dx; y += dy; z += dz; return *this; }
    constexpr Vec3d& mul(double s) noexcept { x *= s; y *= s; z *= s; return *this; }
    constexpr Vec3d& mul(Vec3d const& o) noexcept { x *= o.x; y *= o.y; z *= o.z; return *this; }
    constexpr Vec3d& div(double s) noexcept { x /= s; y /= s; z /= s; return *this; }

    inline bool isFinite() const noexcept {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }

    inline double distance(Vec3d const& o) const noexcept {
        const double dx = x - o.x;
        const double dy = y - o.y;
        const double dz = z - o.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    constexpr bool operator==(Vec3d const& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
    constexpr bool operator!=(Vec3d const& o) const noexcept { return !(*this == o); }
};

constexpr Vec3d operator+(Vec3d const& a, Vec3d const& b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vec3d operator-(Vec3d const& a, Vec3d const& b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vec3d operator-(Vec3d const& a) noexcept { return {-a.x, -a.y, -a.z}; }
constexpr Vec3d operator*(Vec3d const& a, double s) noexcept { return {a.x * s, a.y * s, a.z * s}; }
constexpr double dot(Vec3d const& a, Vec3d const& b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3d cross(Vec3d const& a, Vec3d const& b) noexcept {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}
inline double length(Vec3d const& a) noexcept { return std::sqrt(dot(a, a)); }

struct Transform {
    Vec3d position{};
    Vec3d eulerRot{}; // x = pitch (deg), y = yaw (deg), z = roll (deg)

    constexpr Transform() = default;
    constexpr Transform(Vec3d pos, Vec3d rot) : position(pos), eulerRot(rot) {}
};

struct VectorUtils {
    static inline double length(Vec2d const& vec) noexcept { return std::sqrt(vec.x * vec.x + vec.y * vec.y); }
    static inline double length(double x, double y) noexcept { return std::sqrt(x * x + y * y); }

    static inline Vec2d rotate(Vec2d const& vec, double degrees) noexcept {
        const double radians = degrees * MathUtils::DEG_TO_RAD_D;
        const double s       = std::sin(radians);
        const double c       = std::cos(radians);
        return {(c * vec.x) - (s * vec.y), (s * vec.x) + (c * vec.y)};
    }

    static constexpr Vec2d lerp(Vec2d const& src, Vec2d const& dst, double step) noexcept {
        return {src.x + (dst.x - src.x) * step, src.y + (dst.y - src.y) * step};
    }
};

} // namespace co
