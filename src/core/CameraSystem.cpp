// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include "CameraSystem.hpp"

#include <algorithm>
#include <cmath>
#include "MathUtils.hpp"
#include "SimplexNoise.hpp"

namespace co {

void CameraSystem::notifyOfPlayerAction(double time) noexcept {
    mLastActionTime = time;
}

void CameraSystem::reset() noexcept {
    mCtxInitialized                  = false;
    mCtxCfg                          = ConfigData::Contextual{};
    mPrevCameraEulerRot.set(0.0);
    mPrevEntityVelocity.set(0.0);
    mHasPrevFrame                    = false;
    mLastActionTime                  = 0.0;
    mPrevCameraPerspective           = CameraContext::Perspective::FIRST_PERSON;
    mOffsetTransform                 = Transform{};
    mActiveThisFrame                 = false;
    mPrevVerticalVelocityPitchOffset = 0.0;
    mPrevForwardVelocityPitchOffset  = 0.0;
    mTurningRollTargetOffset         = 0.0;
    mPrevStrafingRollOffset          = 0.0;
    mCameraSwayFactor                = 0.0;
    mCameraSwayFactorTarget          = 0.0;
    mMsInit                          = false;
    mPrevYawNorm                     = 0.0;
    mPrevPitchNorm                   = 0.0;
    mContYaw                         = 0.0;
    mContPitch                       = 0.0;
    mSmYaw                           = 0.0;
    mSmPitch                         = 0.0;
}

void CameraSystem::onCameraUpdate(
    CameraContext const& context,
    ConfigData const&    cfg,
    ScreenShakes&        shakes,
    double               time,
    double               deltaTime
) noexcept {
    if (!std::isfinite(deltaTime) || deltaTime < 0.0) deltaTime = 0.0;

    updateContext(context, cfg, deltaTime);

    // Reset the offset transform
    mOffsetTransform.position.set(0.0);
    mOffsetTransform.eulerRot.set(0.0);

    if (!cfg.general.enabled ||
        (!cfg.general.enableInThirdPerson && context.perspective != CameraContext::Perspective::FIRST_PERSON)) {
        mActiveThisFrame = false;
        return;
    }

    mActiveThisFrame = true;
    shakes.onCameraUpdate(context, cfg, time);

    if (!mHasPrevFrame) {
        mPrevEntityVelocity.set(context.velocity);
        mPrevCameraEulerRot.set(context.transform.eulerRot);
        mPrevCameraPerspective = context.perspective;
        mHasPrevFrame          = true;
        notifyOfPlayerAction(time);
    }

    if (context.velocity != mPrevEntityVelocity ||
        context.transform.eulerRot != mPrevCameraEulerRot) {
        notifyOfPlayerAction(time);
    }

    // XY
    cameraSmoothingOffset(context, mOffsetTransform, deltaTime);
    noiseOffset(context, cfg, mOffsetTransform, time, deltaTime);
    // X
    verticalVelocityPitchOffset(context, mOffsetTransform, deltaTime);
    forwardVelocityPitchOffset(context, mOffsetTransform, deltaTime);
    // Z
    turningRollOffset(context, cfg, mOffsetTransform, deltaTime);
    strafingRollOffset(context, mOffsetTransform, deltaTime);

    mPrevEntityVelocity.set(context.velocity);
    mPrevCameraEulerRot.set(context.transform.eulerRot);
    mPrevCameraPerspective = context.perspective;
}

void CameraSystem::updateContext(CameraContext const& context, ConfigData const& cfg, double deltaTime) noexcept {
    if (!mCtxInitialized) {
        mCtxCfg         = cfg.walking;
        mCtxInitialized = true;
    }

    ConfigData::Contextual const* target = &cfg.walking;
    if (context.isRidingVehicle)      target = &cfg.vehicles;
    else if (context.isRidingMount)   target = &cfg.mounts;
    else if (context.isSwimming)      target = &cfg.swimming;
    else if (context.isFlying)        target = &cfg.flying;
    else if (context.isSprinting)     target = &cfg.sprinting;

    double step = 1.0;
    if (cfg.general.contextTransitionSmoothing > 0.0) {
        step = MathUtils::dampStep(cfg.general.contextTransitionSmoothing, deltaTime);
    }
    mCtxCfg.lerp(mCtxCfg, *target, step);
}

void CameraSystem::modifyCameraTransform(Transform& transform, ScreenShakes const& shakes) const noexcept {
    if (!mActiveThisFrame) return;
    transform.position.add(mOffsetTransform.position);
    transform.eulerRot.add(mOffsetTransform.eulerRot);
    shakes.modifyCameraTransform(transform);
}

void CameraSystem::verticalVelocityPitchOffset(
    CameraContext const& context,
    Transform&           outputTransform,
    double               deltaTime
) noexcept {
    const double multiplier = mCtxCfg.verticalVelocityPitchFactor;
    const double smoothing  = BASE_VERTICAL_PITCH_SMOOTHING * mCtxCfg.verticalVelocitySmoothingFactor;

    double targetOffset = context.velocity.y * multiplier;
    // Apply threshold on target, in order to fix slime block shake.
    if (std::abs(targetOffset) < VERTICAL_PITCH_THRESHOLD) {
        targetOffset = 0.0;
    }
    const double currentOffset = MathUtils::damp(mPrevVerticalVelocityPitchOffset, targetOffset, smoothing, deltaTime);

    outputTransform.eulerRot.x += currentOffset;
    mPrevVerticalVelocityPitchOffset = currentOffset;
}

void CameraSystem::forwardVelocityPitchOffset(
    CameraContext const& context,
    Transform&           outputTransform,
    double               deltaTime
) noexcept {
    const double multiplier = mCtxCfg.forwardVelocityPitchFactor;
    const double smoothing  = BASE_FORWARD_PITCH_SMOOTHING * mCtxCfg.horizontalVelocitySmoothingFactor;

    const double targetOffset  = context.getForwardRelativeVelocity().z * multiplier;
    const double currentOffset = MathUtils::damp(mPrevForwardVelocityPitchOffset, targetOffset, smoothing, deltaTime);

    outputTransform.eulerRot.x += currentOffset;
    mPrevForwardVelocityPitchOffset = currentOffset;
}

void CameraSystem::turningRollOffset(
    CameraContext const& context,
    ConfigData const&    cfg,
    Transform&           outputTransform,
    double               deltaTime
) noexcept {
    const double decaySmoothing = BASE_TURNING_ROLL_SMOOTHING * cfg.general.turningRollSmoothing;
    const double intensity      = BASE_TURNING_ROLL_INTENSITY * cfg.general.turningRollIntensity;
    const double accumulation   = BASE_TURNING_ROLL_ACCUMULATION * cfg.general.turningRollAccumulation;

    // Use unwrapStep so [-180, 180] yaw wrap-around never causes a 360-degree spike.
    double yawDelta = MathUtils::unwrapStep(mPrevCameraEulerRot.y - context.transform.eulerRot.y);

    // Don't spazz out when switching perspectives.
    if (context.perspective != mPrevCameraPerspective) {
        yawDelta = 0.0;
    }

    // Decay
    mTurningRollTargetOffset = MathUtils::damp(mTurningRollTargetOffset, 0.0, decaySmoothing, deltaTime);
    // Accumulation
    mTurningRollTargetOffset = MathUtils::clamp(mTurningRollTargetOffset + (yawDelta * accumulation), -1.0, 1.0);
    // Apply
    const double rollOffset =
        MathUtils::clamp01(turningEasing(std::abs(mTurningRollTargetOffset))) *
        intensity *
        MathUtils::signum(mTurningRollTargetOffset);
    outputTransform.eulerRot.z += rollOffset;
}

double CameraSystem::turningEasing(double x) noexcept {
    // https://easings.net/#easeInOutCubic
    return x < 0.5 ? (4.0 * x * x * x) : (1.0 - std::pow(-2.0 * x + 2.0, 3.0) / 2.0);
}

void CameraSystem::strafingRollOffset(
    CameraContext const& context,
    Transform&           outputTransform,
    double               deltaTime
) noexcept {
    const double multiplier = mCtxCfg.strafingRollFactor;
    const double smoothing  = BASE_STRAFING_ROLL_SMOOTHING * mCtxCfg.horizontalVelocitySmoothingFactor;

    const double target = -context.getForwardRelativeVelocity().x * multiplier;
    const double offset = MathUtils::damp(mPrevStrafingRollOffset, target, smoothing, deltaTime);

    outputTransform.eulerRot.z += offset;
    mPrevStrafingRollOffset = offset;
}

void CameraSystem::noiseOffset(
    CameraContext const& /*context*/,
    ConfigData const&    cfg,
    Transform&           outputTransform,
    double               time,
    double               deltaTime
) noexcept {
    // Fade out if the player turns, moves, or does an interaction.
    if ((time - mLastActionTime) < cfg.general.cameraSwayFadeInDelay) {
        mCameraSwayFactorTarget = 0.0; // Fade-out
    }
    // Only start a fade-in after the last fade-out has ended.
    else if (mCameraSwayFactor == mCameraSwayFactorTarget) {
        mCameraSwayFactorTarget = 1.0; // Fade-in
    }

    const double fadeLength = mCameraSwayFactorTarget > 0.0
        ? cfg.general.cameraSwayFadeInLength
        : cfg.general.cameraSwayFadeOutLength;
    const double fadeStep = fadeLength > 0.0 ? (deltaTime / fadeLength) : 1.0;
    mCameraSwayFactor     = MathUtils::stepTowards(mCameraSwayFactor, mCameraSwayFactorTarget, fadeStep);

    const double scaledIntensity =
        cfg.general.cameraSwayIntensity *
        std::pow(mCameraSwayFactor, CAMERASWAY_FADING_SMOOTHNESS);

    if (!std::isfinite(scaledIntensity) || scaledIntensity == 0.0) return;

    // Wrap the 1D noise coordinate in double precision before casting to float
    // so long play sessions do not lose sub-frame smoothness in float32.
    constexpr double kNoiseDomainPeriod = 2048.0;
    double wrappedX = std::fmod(time * cfg.general.cameraSwayFrequency, kNoiseDomainPeriod);
    if (!std::isfinite(wrappedX)) wrappedX = 0.0;
    const float noiseX = static_cast<float>(wrappedX);

    outputTransform.eulerRot.x += static_cast<double>(SimplexNoise::noise(noiseX, 420.0f)) * scaledIntensity;
    outputTransform.eulerRot.y += static_cast<double>(SimplexNoise::noise(noiseX, 1337.0f)) * scaledIntensity;
}

void CameraSystem::cameraSmoothingOffset(
    CameraContext const& context,
    Transform&           outputTransform,
    double               deltaTime
) noexcept {
    const double cameraSmoothingValue = std::max(0.0, mCtxCfg.cameraSmoothing);

    const double yawNow   = context.transform.eulerRot.y;
    const double pitchNow = context.transform.eulerRot.x;

    // Don't spazz out
    if (!mMsInit || context.perspective != mPrevCameraPerspective) {
        mPrevYawNorm   = yawNow;
        mPrevPitchNorm = pitchNow;
        mContYaw       = yawNow;
        mContPitch     = pitchNow;
        mSmYaw         = yawNow;
        mSmPitch       = pitchNow;
        mMsInit        = true;
        return;
    }

    // Preserve real mouse movement
    const double stepYaw   = MathUtils::unwrapStep(yawNow - mPrevYawNorm);
    const double stepPitch = MathUtils::unwrapStep(pitchNow - mPrevPitchNorm);
    mPrevYawNorm           = yawNow;
    mPrevPitchNorm         = pitchNow;

    mContYaw   += stepYaw;
    mContPitch += stepPitch;

    if (cameraSmoothingValue <= MOUSE_SMOOTHING_THRESHOLD) {
        mSmYaw   = mContYaw;
        mSmPitch = mContPitch;
        return;
    }

    const double k    = BASE_MOUSE_SMOOTHING / cameraSmoothingValue;
    const double step = 1.0 - std::exp(-k * std::max(0.0, deltaTime));

    const double dYaw   = mContYaw - mSmYaw;
    const double dPitch = mContPitch - mSmPitch;

    mSmYaw   += dYaw * step;
    mSmPitch += dPitch * step;

    // Apply an offset so base + offset == smoothed angles this frame
    const double yawOffset   = MathUtils::wrapDiff(mSmYaw - yawNow);
    const double pitchOffset = MathUtils::wrapDiff(mSmPitch - pitchNow);

    outputTransform.eulerRot.y += yawOffset;
    outputTransform.eulerRot.x += pitchOffset;
}

} // namespace co
