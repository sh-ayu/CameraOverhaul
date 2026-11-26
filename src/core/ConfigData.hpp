// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <string>
#include "MathUtils.hpp"

namespace co {

struct ConfigData {
    struct General {
        bool   enabled                    = true;
        bool   enableInThirdPerson        = true;
        double contextTransitionSmoothing = 0.1;
        // Turning Roll
        double turningRollAccumulation    = 1.0;
        double turningRollIntensity       = 1.25;
        double turningRollSmoothing       = 1.0;
        // Sway
        double cameraSwayIntensity        = 0.60;
        double cameraSwayFrequency        = 0.16;
        double cameraSwayFadeInDelay      = 0.15;
        double cameraSwayFadeInLength     = 5.0;
        double cameraSwayFadeOutLength    = 0.75;
        // ScreenShakes
        double screenShakesMaxIntensity   = 2.5;
        double screenShakesMaxFrequency   = 6.0;
        double explosionTrauma            = 1.00;
        double thunderTrauma              = 0.05;
        double handSwingTrauma            = 0.03;
    };

    struct Contextual {
        double strafingRollFactor                = 10.0;
        double forwardVelocityPitchFactor        = 7.0;
        double verticalVelocityPitchFactor       = 2.5;
        double horizontalVelocitySmoothingFactor = 1.0;
        double verticalVelocitySmoothingFactor   = 1.0;
        // Camera smoothing
        double cameraSmoothing                   = 0.0;

        constexpr void lerp(Contextual const& a, Contextual const& b, double step) noexcept {
            strafingRollFactor                = MathUtils::lerp(a.strafingRollFactor, b.strafingRollFactor, step);
            forwardVelocityPitchFactor        = MathUtils::lerp(a.forwardVelocityPitchFactor, b.forwardVelocityPitchFactor, step);
            verticalVelocityPitchFactor       = MathUtils::lerp(a.verticalVelocityPitchFactor, b.verticalVelocityPitchFactor, step);
            horizontalVelocitySmoothingFactor = MathUtils::lerp(a.horizontalVelocitySmoothingFactor, b.horizontalVelocitySmoothingFactor, step);
            verticalVelocitySmoothingFactor   = MathUtils::lerp(a.verticalVelocitySmoothingFactor, b.verticalVelocitySmoothingFactor, step);
            cameraSmoothing                   = MathUtils::lerp(a.cameraSmoothing, b.cameraSmoothing, step);
        }
    };

    // Bedrock / LeviLamina client-specific convenience settings (non-conflicting extension).
    struct Client {
        std::string openMenuKey      = "none"; // "none" = no hotkey (command-only), or e.g. "F9"
        bool        autoReloadConfig = true;   // Watch cameraoverhaul.toml for live edits
    };

    static constexpr int CONFIG_VERSION = 3;

    int        configVersion = CONFIG_VERSION;
    General    general{};
    Contextual walking{};
    Contextual sprinting{};
    Contextual swimming{};
    Contextual flying{};
    Contextual mounts{};
    Contextual vehicles{};
    Client     client{};

    ConfigData() {
        // Sprinting
        sprinting.strafingRollFactor         = 12.5;
        sprinting.forwardVelocityPitchFactor = 9.5;
        // Flying
        flying.strafingRollFactor *= -1.0;
        // Swimming
        swimming.strafingRollFactor          *= -3.0;
        swimming.forwardVelocityPitchFactor  *= 3.0;
        swimming.verticalVelocityPitchFactor *= 3.0;
        // Mounts
        mounts.strafingRollFactor         *= 2.0;
        mounts.forwardVelocityPitchFactor *= 0.5;
        // Vehicles
        vehicles.strafingRollFactor          *= 0.5;
        vehicles.forwardVelocityPitchFactor  *= 0.5;
        vehicles.verticalVelocityPitchFactor *= 2.0;
        // Mouse smoothing (upstream defaults)
        sprinting.cameraSmoothing = 0.6;
        swimming.cameraSmoothing  = 1.5;
        flying.cameraSmoothing    = 1.0;
        mounts.cameraSmoothing    = 1.0;
        vehicles.cameraSmoothing  = 0.0;
    }

    static inline void applyPvpNoSmoothingPreset(ConfigData& cfg) noexcept {
        cfg.walking.cameraSmoothing   = 0.0;
        cfg.sprinting.cameraSmoothing = 0.0;
        cfg.swimming.cameraSmoothing  = 0.0;
        cfg.flying.cameraSmoothing    = 0.0;
        cfg.mounts.cameraSmoothing    = 0.0;
        cfg.vehicles.cameraSmoothing  = 0.0;
    }

    static inline void applyUpstreamDefaultPreset(ConfigData& cfg) {
        auto preservedClient = cfg.client;
        cfg                  = ConfigData{};
        cfg.client           = std::move(preservedClient);
    }

    inline bool isPvpNoSmoothingActive() const noexcept {
        return walking.cameraSmoothing <= 0.001 &&
               sprinting.cameraSmoothing <= 0.001 &&
               swimming.cameraSmoothing <= 0.001 &&
               flying.cameraSmoothing <= 0.001 &&
               mounts.cameraSmoothing <= 0.001 &&
               vehicles.cameraSmoothing <= 0.001;
    }
};

} // namespace co
