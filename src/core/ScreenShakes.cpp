// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include "ScreenShakes.hpp"

#include <bit>
#include <cmath>
#include "MathUtils.hpp"
#include "SimplexNoise.hpp"

namespace co {

bool ScreenShakes::isHandleValidLocked(uint64_t handle) const noexcept {
    if (handle == 0ull) return false;
    const int idx = extractIndex(handle);
    if (idx < 0 || idx >= static_cast<int>(kMaxSlots)) return false;
    if ((mInstanceMask & (1ull << idx)) == 0ull) return false;
    return mInstances[static_cast<size_t>(idx)].version == extractVersion(handle);
}

uint64_t ScreenShakes::createLocked(double now) noexcept {
    // Upstream checks `instanceMask == Long.MAX_VALUE` (63 usable bits in signed long, or all 64 in uint64_t).
    if (mInstanceMask == ~0ull) return 0ull;

    const int index = std::countr_zero(~mInstanceMask);
    if (index < 0 || index >= static_cast<int>(kMaxSlots)) return 0ull;

    Slot& slot = mInstances[static_cast<size_t>(index)];
    if (slot.version == 0) slot.version = 1;
    const uint16_t version = slot.version;

    mInstanceMask |= (1ull << index);
    slot.setDefaults(now);
    return constructHandle(index, version);
}

uint64_t ScreenShakes::spawn(Params const& params, double now) noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    const uint64_t handle = createLocked(now);
    if (handle == 0ull) return 0ull;

    Slot& s = mInstances[static_cast<size_t>(extractIndex(handle))];
    s.trauma          = params.trauma;
    s.radius          = params.radius;
    s.frequency       = params.frequency;
    s.lengthInSeconds = params.lengthInSeconds;
    s.position        = params.position;
    return handle;
}

uint64_t ScreenShakes::recreateAndSet(uint64_t handle, Params const& params, double now) noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    if (!isHandleValidLocked(handle)) {
        handle = createLocked(now);
        if (handle == 0ull) return 0ull;
    } else {
        mInstances[static_cast<size_t>(extractIndex(handle))].setDefaults(now);
    }

    Slot& s = mInstances[static_cast<size_t>(extractIndex(handle))];
    s.trauma          = params.trauma;
    s.radius          = params.radius;
    s.frequency       = params.frequency;
    s.lengthInSeconds = params.lengthInSeconds;
    s.position        = params.position;
    return handle;
}

uint64_t ScreenShakes::spawnExplosionDeduped(
    Vec3d const& pos,
    float        radius,
    float        trauma,
    float        lengthSec,
    double       now
) noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    for (auto const& rec : mRecentExplosions) {
        if ((now - rec.time) >= 0.0 && (now - rec.time) <= 0.15 && rec.pos.isFinite() && pos.isFinite()) {
            if (rec.pos.distance(pos) <= 2.5) {
                return 0ull; // Already recorded by the other hook path.
            }
        }
    }
    mRecentExplosions[mRecentExplosionNext] = RecentExplosion{pos, now};
    mRecentExplosionNext                    = (mRecentExplosionNext + 1) % kRecentExplosionSlots;

    const uint64_t handle = createLocked(now);
    if (handle == 0ull) return 0ull;

    Slot& s = mInstances[static_cast<size_t>(extractIndex(handle))];
    s.position        = pos;
    s.radius          = radius;
    s.trauma          = trauma;
    s.lengthInSeconds = lengthSec;
    return handle;
}

void ScreenShakes::onCameraUpdate(CameraContext const& context, ConfigData const& cfg, double now) noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    Vec3d noise{};
    getNoiseAtPositionLocked(context.transform.position, cfg, now, noise);
    noise.mul(cfg.general.screenShakesMaxIntensity);
    mCalculatedOffset = noise;
}

void ScreenShakes::modifyCameraTransform(Transform& transform) const noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    transform.eulerRot.add(mCalculatedOffset);
}

void ScreenShakes::getNoiseAtPosition(Vec3d const& position, ConfigData const& cfg, double now, Vec3d& noiseOut) noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    getNoiseAtPositionLocked(position, cfg, now, noiseOut);
}

void ScreenShakes::getNoiseAtPositionLocked(Vec3d const& position, ConfigData const& cfg, double now, Vec3d& noiseOut) noexcept {
    uint64_t mask = mInstanceMask;
    constexpr double kNoiseDomainPeriod = 2048.0;
    const double sampleBaseD = now * cfg.general.screenShakesMaxFrequency;

    float total = 0.0f;
    noiseOut.set(0.0);

    while (mask != 0ull) {
        const int index = std::countr_zero(mask);
        mask &= ~(1ull << index);

        Slot& ss = mInstances[static_cast<size_t>(index)];
        const float progress = ss.lengthInSeconds > 0.0f
            ? static_cast<float>(MathUtils::clamp((now - ss.startTime) / static_cast<double>(ss.lengthInSeconds), 0.0, 1.0))
            : 1.0f;

        if (progress >= 1.0f) {
            // Free stale entry.
            mInstanceMask &= ~(1ull << index);
            ss.version = static_cast<uint16_t>(ss.version + 1u);
            if (ss.version == 0) ss.version = 1;
            continue;
        }

        const float decay = 1.0f - progress;
        float intensity   = MathUtils::clamp(ss.trauma, 0.0f, 1.0f) * (decay * decay);

        if (ss.hasPosition() && position.isFinite() && ss.radius > 0.0f) {
            const float distance       = static_cast<float>(position.distance(ss.position));
            const float distRatio      = distance / ss.radius;
            const float distanceFactor = 1.0f - (distRatio < 1.0f ? distRatio : 1.0f);
            intensity *= (distanceFactor * distanceFactor);
        }

        if (intensity <= 0.0f || !std::isfinite(intensity)) continue;

        double wrappedSample = std::fmod(sampleBaseD * static_cast<double>(ss.frequency), kNoiseDomainPeriod);
        if (!std::isfinite(wrappedSample)) wrappedSample = 0.0;
        const float sampleStep = static_cast<float>(wrappedSample);
        noiseOut.add(
            static_cast<double>(SimplexNoise::noise(sampleStep, -69.0f) * intensity),
            static_cast<double>(SimplexNoise::noise(sampleStep, -420.0f) * intensity),
            static_cast<double>(SimplexNoise::noise(sampleStep, -1337.0f) * intensity)
        );
        total += intensity;
    }

    // Don't go overboard.
    if (total > 1.0f) {
        noiseOut.div(static_cast<double>(total));
    }
}

void ScreenShakes::clear() noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    mInstanceMask = 0ull;
    mCalculatedOffset.set(0.0);
    for (auto& s : mInstances) {
        s.version = static_cast<uint16_t>(s.version + 1u);
        if (s.version == 0) s.version = 1;
    }
    for (auto& rec : mRecentExplosions) {
        rec.time = -1e9;
    }
}

int ScreenShakes::activeCount() const noexcept {
    std::lock_guard<std::mutex> lock(mMutex);
    return static_cast<int>(std::popcount(mInstanceMask));
}

} // namespace co
