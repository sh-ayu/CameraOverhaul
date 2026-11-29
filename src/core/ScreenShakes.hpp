// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <mutex>
#include "CameraContext.hpp"
#include "ConfigData.hpp"
#include "Transform.hpp"

namespace co {

// Thread-safe faithful port of mirsario.cameraoverhaul.ScreenShakes.
class ScreenShakes {
public:
    struct Slot {
        float    trauma          = 0.5f;
        float    radius          = 10.0f;
        float    frequency       = 1.0f;
        float    lengthInSeconds = 2.0f;
        Vec3d    position{std::numeric_limits<double>::infinity()}; // Infinity for positionless.
        double   startTime       = 0.0;
        uint16_t version         = 1;

        inline bool hasPosition() const noexcept { return position.isFinite(); }

        inline void setDefaults(double now) noexcept {
            trauma          = 0.5f;
            radius          = 10.0f;
            frequency       = 1.0f;
            lengthInSeconds = 2.0f;
            position.set(std::numeric_limits<double>::infinity());
            startTime       = now;
        }
    };

    struct Params {
        float trauma          = 0.5f;
        float radius          = 10.0f;
        float frequency       = 1.0f;
        float lengthInSeconds = 2.0f;
        Vec3d position{std::numeric_limits<double>::infinity()};
    };

    ScreenShakes() = default;

    // Creates a new shake slot with the given parameters and returns its versioned handle (0 if full).
    uint64_t spawn(Params const& params, double now) noexcept;

    // Recreates an existing handle (or creates a new slot if expired/invalid) and applies params.
    uint64_t recreateAndSet(uint64_t handle, Params const& params, double now) noexcept;

    // Spawns an explosion shake with short-window spatial deduplication (prevents double-trigger
    // when both Explosion::explode and LevelEventPacket fire for the same explosion).
    uint64_t spawnExplosionDeduped(Vec3d const& pos, float radius, float trauma, float lengthSec, double now) noexcept;

    void onCameraUpdate(CameraContext const& context, ConfigData const& cfg, double now) noexcept;
    void modifyCameraTransform(Transform& transform) const noexcept;
    void getNoiseAtPosition(Vec3d const& position, ConfigData const& cfg, double now, Vec3d& noiseOut) noexcept;

    void clear() noexcept;

    // Diagnostic helper for unit tests.
    int activeCount() const noexcept;

private:
    static constexpr size_t kMaxSlots = 64;

    static constexpr int extractIndex(uint64_t handle) noexcept {
        return static_cast<int>(handle & 0xFFFFFFFFull);
    }
    static constexpr uint16_t extractVersion(uint64_t handle) noexcept {
        return static_cast<uint16_t>((handle >> 32) & 0xFFFFull);
    }
    static constexpr uint64_t constructHandle(int index, uint16_t version) noexcept {
        return static_cast<uint64_t>(static_cast<uint32_t>(index)) |
               (static_cast<uint64_t>(version) << 32);
    }

    bool isHandleValidLocked(uint64_t handle) const noexcept;
    uint64_t createLocked(double now) noexcept;
    void getNoiseAtPositionLocked(Vec3d const& position, ConfigData const& cfg, double now, Vec3d& noiseOut) noexcept;

    mutable std::mutex          mMutex{};
    std::array<Slot, kMaxSlots> mInstances{};
    uint64_t                    mInstanceMask = 0;
    Vec3d                       mCalculatedOffset{};

    // Deduplication ring for recent explosions.
    struct RecentExplosion {
        Vec3d  pos{};
        double time = -1e9;
    };
    static constexpr size_t                   kRecentExplosionSlots = 8;
    std::array<RecentExplosion, kRecentExplosionSlots> mRecentExplosions{};
    size_t                                    mRecentExplosionNext = 0;
};

} // namespace co
