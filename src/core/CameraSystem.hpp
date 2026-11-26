// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include "CameraContext.hpp"
#include "ConfigData.hpp"
#include "ScreenShakes.hpp"
#include "Transform.hpp"

namespace co {

// Faithful port of mirsario.cameraoverhaul.CameraSystem.
class CameraSystem {
public:
    CameraSystem() = default;

    void notifyOfPlayerAction(double time) noexcept;

    void onCameraUpdate(
        CameraContext const& context,
        ConfigData const&    cfg,
        ScreenShakes&        shakes,
        double               time,
        double               deltaTime
    ) noexcept;

    void modifyCameraTransform(Transform& transform, ScreenShakes const& shakes) const noexcept;

    // Resets all temporal integrators (e.g. on world leave / dimension change / mod re-enable).
    void reset() noexcept;

    // Read-only accessors for diagnostics & unit tests.
    Transform const& offsetTransform() const noexcept { return mOffsetTransform; }
    ConfigData::Contextual const& activeContextConfig() const noexcept { return mCtxCfg; }
    bool activeInCurrentFrame() const noexcept { return mActiveThisFrame; }

private:
    void updateContext(CameraContext const& context, ConfigData const& cfg, double deltaTime) noexcept;
    void verticalVelocityPitchOffset(CameraContext const& context, Transform& outputTransform, double deltaTime) noexcept;
    void forwardVelocityPitchOffset(CameraContext const& context, Transform& outputTransform, double deltaTime) noexcept;
    void turningRollOffset(CameraContext const& context, ConfigData const& cfg, Transform& outputTransform, double deltaTime) noexcept;
    void strafingRollOffset(CameraContext const& context, Transform& outputTransform, double deltaTime) noexcept;
    void noiseOffset(CameraContext const& context, ConfigData const& cfg, Transform& outputTransform, double time, double deltaTime) noexcept;
    void cameraSmoothingOffset(CameraContext const& context, Transform& outputTransform, double deltaTime) noexcept;

    static double turningEasing(double x) noexcept;

    static constexpr double BASE_VERTICAL_PITCH_SMOOTHING = 0.00004;
    static constexpr double VERTICAL_PITCH_THRESHOLD      = 0.4;
    static constexpr double BASE_FORWARD_PITCH_SMOOTHING  = 0.008;
    static constexpr double BASE_TURNING_ROLL_ACCUMULATION = 0.0048;
    static constexpr double BASE_TURNING_ROLL_INTENSITY   = 1.25;
    static constexpr double BASE_TURNING_ROLL_SMOOTHING   = 0.0825;
    static constexpr double BASE_STRAFING_ROLL_SMOOTHING  = 0.008;
    static constexpr double CAMERASWAY_FADING_SMOOTHNESS  = 3.0;
    static constexpr double BASE_MOUSE_SMOOTHING          = 16.0;
    static constexpr double MOUSE_SMOOTHING_THRESHOLD     = 0.001;

    bool                   mCtxInitialized    = false;
    ConfigData::Contextual mCtxCfg{};
    Vec3d                  mPrevCameraEulerRot{};
    Vec3d                  mPrevEntityVelocity{};
    bool                   mHasPrevFrame      = false;
    double                 mLastActionTime    = 0.0;
    CameraContext::Perspective mPrevCameraPerspective = CameraContext::Perspective::FIRST_PERSON;
    Transform              mOffsetTransform{};
    bool                   mActiveThisFrame   = false;

    double mPrevVerticalVelocityPitchOffset = 0.0;
    double mPrevForwardVelocityPitchOffset  = 0.0;
    double mTurningRollTargetOffset         = 0.0;
    double mPrevStrafingRollOffset          = 0.0;
    double mCameraSwayFactor                = 0.0;
    double mCameraSwayFactorTarget          = 0.0;

    bool   mMsInit       = false;
    double mPrevYawNorm  = 0.0;
    double mPrevPitchNorm = 0.0;
    double mContYaw      = 0.0;
    double mContPitch    = 0.0;
    double mSmYaw        = 0.0;
    double mSmPitch      = 0.0;
};

} // namespace co
