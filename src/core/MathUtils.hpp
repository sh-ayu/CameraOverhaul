// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <cmath>

namespace co {

struct MathUtils {
    static constexpr double PI         = 3.14159265358979323846;
    static constexpr float  DEG_TO_RAD = static_cast<float>(PI / 180.0);
    static constexpr float  RAD_TO_DEG = static_cast<float>(180.0 / PI);
    static constexpr double DEG_TO_RAD_D = PI / 180.0;
    static constexpr double RAD_TO_DEG_D = 180.0 / PI;

    static constexpr float clamp(float value, float minVal, float maxVal) noexcept {
        return value < minVal ? minVal : (value > maxVal ? maxVal : value);
    }

    static constexpr double clamp(double value, double minVal, double maxVal) noexcept {
        return value < minVal ? minVal : (value > maxVal ? maxVal : value);
    }

    static constexpr float clamp01(float value) noexcept {
        return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
    }

    static constexpr double clamp01(double value) noexcept {
        return value < 0.0 ? 0.0 : (value > 1.0 ? 1.0 : value);
    }

    static constexpr float lerp(float a, float b, float time) noexcept {
        return a + (b - a) * clamp01(time);
    }

    static constexpr double lerp(double a, double b, double time) noexcept {
        return a + (b - a) * clamp01(time);
    }

    // Framerate-agnostic smoothing.
    // https://www.rorydriscoll.com/2016/03/07/frame-rate-independent-damping-using-lerp
    static inline float dampStep(float smoothing, float dt) noexcept {
        if (!std::isfinite(smoothing) || !std::isfinite(dt) || dt <= 0.0f) return 0.0f;
        const float base = smoothing * smoothing;
        if (base <= 0.0f) return 1.0f;
        return 1.0f - std::pow(base, dt);
    }

    static inline double dampStep(double smoothing, double dt) noexcept {
        if (!std::isfinite(smoothing) || !std::isfinite(dt) || dt <= 0.0) return 0.0;
        const double base = smoothing * smoothing;
        if (base <= 0.0) return 1.0;
        return 1.0 - std::pow(base, dt);
    }

    static inline float damp(float source, float destination, float smoothing, float dt) noexcept {
        return lerp(source, destination, dampStep(smoothing, dt));
    }

    static inline double damp(double source, double destination, double smoothing, double dt) noexcept {
        return lerp(source, destination, dampStep(smoothing, dt));
    }

    static constexpr double stepTowards(double current, double target, double step) noexcept {
        if (current < target) {
            const double next = current + step;
            return next < target ? next : target;
        } else if (current > target) {
            const double next = current - step;
            return next > target ? next : target;
        }
        return current;
    }

    // Unwrap a single angular step into (-180, 180] so seam crossings don't spike by 360.
    static inline double unwrapStep(double d) noexcept {
        if (!std::isfinite(d)) return 0.0;
        d = std::fmod(d, 360.0);
        if (d <= -180.0) d += 360.0;
        else if (d > 180.0) d -= 360.0;
        return d;
    }

    // Wrap any angle difference to (-180, 180] for stable per-frame offsets.
    static inline double wrapDiff(double d) noexcept {
        if (!std::isfinite(d)) return 0.0;
        d = std::fmod(d, 360.0);
        if (d <= -180.0) d += 360.0;
        else if (d > 180.0) d -= 360.0;
        return d;
    }

    static constexpr double signum(double x) noexcept {
        return (x > 0.0) ? 1.0 : ((x < 0.0) ? -1.0 : 0.0);
    }
};

} // namespace co
