// xmake's release mode appends -DNDEBUG after add_undefines, so force assertions on here.
#undef NDEBUG

// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>

#include "core/CameraContext.hpp"
#include "core/CameraSystem.hpp"
#include "core/CommandParser.hpp"
#include "core/ConfigData.hpp"
#include "core/ConfigToml.hpp"
#include "core/MathUtils.hpp"
#include "core/ScreenShakes.hpp"
#include "core/SimplexNoise.hpp"
#include "core/Transform.hpp"
#include "core/ViewMatrixMath.hpp"

namespace {

bool approx(double a, double b, double eps = 1e-6) {
    return std::isfinite(a) && std::isfinite(b) && std::abs(a - b) <= eps;
}

co::ViewMatrixRows makeVanillaView(double yawDeg, double pitchDeg, co::Vec3d const& camPos) {
    const double yaw = yawDeg * co::MathUtils::DEG_TO_RAD_D;
    const double pit = pitchDeg * co::MathUtils::DEG_TO_RAD_D;
    const double sy = std::sin(yaw), cy = std::cos(yaw);
    const double sp = std::sin(pit), cp = std::cos(pit);

    // Minecraft convention: yaw=0 -> +Z, yaw=+90 -> -X, pitch>0 -> down (-Y).
    const co::Vec3d fwd{-sy * cp, -sp, cy * cp};
    const co::Vec3d rgt{-cy, 0.0, -sy};
    const co::Vec3d up = co::cross(rgt, fwd);

    co::ViewMatrixRows v{};
    v.m[0][0] = rgt.x;  v.m[0][1] = rgt.y;  v.m[0][2] = rgt.z;  v.m[0][3] = -co::dot(rgt, camPos);
    v.m[1][0] = up.x;   v.m[1][1] = up.y;   v.m[1][2] = up.z;   v.m[1][3] = -co::dot(up, camPos);
    v.m[2][0] = -fwd.x; v.m[2][1] = -fwd.y; v.m[2][2] = -fwd.z; v.m[2][3] =  co::dot(fwd, camPos);
    v.m[3][0] = 0.0;    v.m[3][1] = 0.0;    v.m[3][2] = 0.0;    v.m[3][3] = 1.0;
    return v;
}

void testMathUtils() {
    assert(approx(co::MathUtils::clamp(5.0, 0.0, 2.0), 2.0));
    assert(approx(co::MathUtils::clamp(-3.0, 0.0, 2.0), 0.0));
    assert(approx(co::MathUtils::lerp(10.0, 20.0, 0.25), 12.5));
    assert(approx(co::MathUtils::stepTowards(0.0, 1.0, 0.3), 0.3));
    assert(approx(co::MathUtils::stepTowards(0.9, 1.0, 0.3), 1.0));
    assert(approx(co::MathUtils::stepTowards(0.2, 0.0, 0.5), 0.0));

    // Unwrap seam crossing: +179 -> -179 is +2 deg, not -358 deg.
    assert(approx(co::MathUtils::unwrapStep(-179.0 - 179.0), 2.0));
    assert(approx(co::MathUtils::unwrapStep(179.0 - (-179.0)), -2.0));
    assert(approx(co::MathUtils::wrapDiff(370.0), 10.0));
    assert(approx(co::MathUtils::wrapDiff(-370.0), -10.0));

    // Framerate-independent damping: 2 steps of dt/2 must equal 1 step of dt.
    const double oneStep = co::MathUtils::damp(0.0, 10.0, 0.08, 0.1);
    double twoSteps = co::MathUtils::damp(0.0, 10.0, 0.08, 0.05);
    twoSteps        = co::MathUtils::damp(twoSteps, 10.0, 0.08, 0.05);
    assert(approx(oneStep, twoSteps, 1e-9));
}

void testSimplexNoise() {
    // Verify boundedness, determinism, continuity, and non-triviality across upstream seeds.
    float minVal = 1e9f, maxVal = -1e9f;
    for (int i = 0; i < 500; ++i) {
        const float x = static_cast<float>(i) * 0.037f;
        const float v1 = co::SimplexNoise::noise(x, 420.0f);
        const float v2 = co::SimplexNoise::noise(x, 1337.0f);
        const float v3 = co::SimplexNoise::noise(x, -69.0f);
        assert(std::isfinite(v1) && std::abs(v1) <= 1.05f);
        assert(std::isfinite(v2) && std::abs(v2) <= 1.05f);
        assert(std::isfinite(v3) && std::abs(v3) <= 1.05f);
        if (v1 < minVal) minVal = v1;
        if (v1 > maxVal) maxVal = v1;
    }
    assert(maxVal - minVal > 0.5f);
    // Deterministic check.
    assert(co::SimplexNoise::noise(1.25f, 420.0f) == co::SimplexNoise::noise(1.25f, 420.0f));
    // Non-finite and out-of-int32-range inputs must remain UB-free and finite.
    assert(co::SimplexNoise::noise(std::numeric_limits<float>::quiet_NaN(), 0.0f) == 0.0f);
    assert(co::SimplexNoise::noise(0.0f, std::numeric_limits<float>::infinity()) == 0.0f);
    assert(std::isfinite(co::SimplexNoise::noise(1e20f, -1e20f)));
}

void testConfigDefaultsAndTomlRoundTrip() {
    co::ConfigData def{};
    assert(def.configVersion == 3);
    assert(def.general.enabled == true);
    assert(def.general.enableInThirdPerson == true);
    assert(approx(def.general.contextTransitionSmoothing, 0.1));
    assert(approx(def.general.turningRollIntensity, 1.25));
    assert(approx(def.general.cameraSwayIntensity, 0.60));
    assert(approx(def.general.screenShakesMaxIntensity, 2.5));
    assert(approx(def.general.explosionTrauma, 1.00));
    assert(approx(def.general.thunderTrauma, 0.05));
    assert(approx(def.general.handSwingTrauma, 0.03));

    // Contextual defaults matching upstream ConfigData.java
    assert(approx(def.walking.strafingRollFactor, 10.0));
    assert(approx(def.walking.forwardVelocityPitchFactor, 7.0));
    assert(approx(def.walking.verticalVelocityPitchFactor, 2.5));
    assert(approx(def.walking.cameraSmoothing, 0.0));

    assert(approx(def.sprinting.strafingRollFactor, 12.5));
    assert(approx(def.sprinting.forwardVelocityPitchFactor, 9.5));
    assert(approx(def.sprinting.cameraSmoothing, 0.6));

    assert(approx(def.flying.strafingRollFactor, -10.0));
    assert(approx(def.flying.cameraSmoothing, 1.0));

    assert(approx(def.swimming.strafingRollFactor, -30.0));
    assert(approx(def.swimming.forwardVelocityPitchFactor, 21.0));
    assert(approx(def.swimming.verticalVelocityPitchFactor, 7.5));
    assert(approx(def.swimming.cameraSmoothing, 1.5));

    assert(approx(def.mounts.strafingRollFactor, 20.0));
    assert(approx(def.mounts.forwardVelocityPitchFactor, 3.5));
    assert(approx(def.mounts.cameraSmoothing, 1.0));

    assert(approx(def.vehicles.strafingRollFactor, 5.0));
    assert(approx(def.vehicles.forwardVelocityPitchFactor, 3.5));
    assert(approx(def.vehicles.verticalVelocityPitchFactor, 5.0));
    assert(approx(def.vehicles.cameraSmoothing, 0.0));

    // Modify several values, serialize, parse back, verify exact preservation.
    co::ConfigData custom{};
    custom.general.enableInThirdPerson = false;
    custom.general.turningRollIntensity = 2.0;
    custom.general.explosionTrauma = 0.75;
    custom.walking.strafingRollFactor = -15.5;
    custom.flying.cameraSmoothing = 2.25;

    const std::string toml = co::serializeConfigToml(custom);
    assert(!toml.empty());
    assert(toml.find("[general]") != std::string::npos);
    assert(toml.find("[vehicles]") != std::string::npos);

    const auto parsed = co::parseConfigToml(toml);
    assert(parsed.ok);
    assert(!parsed.resetForVersion);
    assert(!parsed.missingKeys);
    assert(parsed.config.general.enableInThirdPerson == false);
    assert(approx(parsed.config.general.turningRollIntensity, 2.0));
    assert(approx(parsed.config.general.explosionTrauma, 0.75));
    assert(approx(parsed.config.walking.strafingRollFactor, -15.5));
    assert(approx(parsed.config.flying.cameraSmoothing, 2.25));

    // Partial file is flagged as missingKeys so startup migrates it without clobbering complete files.
    const auto partial = co::parseConfigToml("configVersion = 3\n[general]\nenabled = false\n");
    assert(partial.ok);
    assert(!partial.resetForVersion);
    assert(partial.missingKeys);
    assert(partial.config.general.enabled == false);

    // Version migration reset (version < 3 resets to defaults).
    const auto oldVer = co::parseConfigToml("configVersion = 2\n[general]\nenabled = false\n");
    assert(oldVer.resetForVersion);
    assert(oldVer.config.configVersion == 3);
    assert(oldVer.config.general.enabled == true);

    // Invalid values are flagged per key; hot reload restores them from the previous config while
    // valid edits in the same file still apply and missing keys still fall back to defaults.
    const auto typo = co::parseConfigToml(
        "configVersion = 3\n"
        "[general]\nturningRollIntensity = 1.5x\nexplosionTrauma = 0.5\nenabled = maybe\n"
        "[sprinting]\ncameraSmoothing = abc\nstrafingRollFactor = 7.0\n"
        "[client]\nopenMenuKey = NotAKey\n"
    );
    assert(typo.ok);
    assert(!typo.resetForVersion);
    assert(typo.invalidKeysMask != 0);
    assert(typo.notes.find("invalid turningRollIntensity") != std::string::npos);
    assert(approx(typo.config.general.turningRollIntensity, def.general.turningRollIntensity));

    co::ConfigData previous{};
    previous.general.turningRollIntensity = 2.75;
    previous.general.enabled              = false;
    previous.general.thunderTrauma        = 0.9;  // absent from the file -> default, not previous
    previous.sprinting.cameraSmoothing    = 4.5;
    previous.walking.cameraSmoothing      = 3.0;  // absent from the file -> default
    previous.client.openMenuKey           = "F7";

    co::ConfigData merged = typo.config;
    co::restoreInvalidKeys(merged, previous, typo.invalidKeysMask);
    assert(approx(merged.general.turningRollIntensity, 2.75));
    assert(merged.general.enabled == false);
    assert(approx(merged.general.explosionTrauma, 0.5));
    assert(approx(merged.general.thunderTrauma, def.general.thunderTrauma));
    assert(approx(merged.sprinting.cameraSmoothing, 4.5));
    assert(approx(merged.sprinting.strafingRollFactor, 7.0));
    assert(approx(merged.walking.cameraSmoothing, def.walking.cameraSmoothing));
    assert(merged.client.openMenuKey == "F7");

    // A clean file reports no invalid keys, so restoreInvalidKeys is a no-op.
    assert(parsed.invalidKeysMask == 0);
    co::ConfigData untouched = parsed.config;
    co::restoreInvalidKeys(untouched, previous, parsed.invalidKeysMask);
    assert(approx(untouched.general.turningRollIntensity, 2.0));
    assert(untouched.general.enabled == true);

    // A version reset discards everything (upstream behaviour), including invalid-key tracking.
    const auto oldVerTypo = co::parseConfigToml("configVersion = 2\n[general]\nturningRollIntensity = 1.5x\n");
    assert(oldVerTypo.resetForVersion);
    assert(oldVerTypo.invalidKeysMask == 0);
}

void testForwardRelativeVelocityAndCameraEffects() {
    co::ConfigData cfg{};
    cfg.general.cameraSwayIntensity = 0.0; // isolate motion effects
    co::CameraSystem sys{};
    co::ScreenShakes shakes{};

    // Facing +Z (yaw=0), strafing right (-X) should produce positive roll (+Z tilt = right tilt).
    co::CameraContext ctx{};
    ctx.perspective = co::CameraContext::Perspective::FIRST_PERSON;
    ctx.transform.eulerRot = {0.0, 0.0, 0.0};
    ctx.velocity = {-0.25, 0.0, 0.0}; // moving right while facing +Z

    const co::Vec3d relRight = ctx.getForwardRelativeVelocity();
    assert(approx(relRight.x, -0.25));
    assert(approx(relRight.z, 0.0));

    double t = 0.0;
    const double dt = 1.0 / 60.0;
    for (int i = 0; i < 60; ++i) {
        t += dt;
        sys.onCameraUpdate(ctx, cfg, shakes, t, dt);
    }
    co::Transform out = ctx.transform;
    sys.modifyCameraTransform(out, shakes);
    // Target strafing roll = -(-0.25) * 10.0 = +2.5 deg.
    assert(out.eulerRot.z > 2.0 && out.eulerRot.z <= 2.55);

    // Moving forward (+Z while facing +Z) should tilt pitch slightly down (+X).
    sys.reset();
    ctx.velocity = {0.0, 0.0, 0.25};
    t = 0.0;
    for (int i = 0; i < 60; ++i) {
        t += dt;
        sys.onCameraUpdate(ctx, cfg, shakes, t, dt);
    }
    out = ctx.transform;
    sys.modifyCameraTransform(out, shakes);
    // Target forward pitch = 0.25 * 7.0 = +1.75 deg.
    assert(out.eulerRot.x > 1.4 && out.eulerRot.x <= 1.8);

    // Turning roll across the -180/+180 yaw seam must NOT spike!
    sys.reset();
    ctx.velocity = {0.0, 0.0, 0.0};
    ctx.transform.eulerRot = {0.0, 179.0, 0.0};
    sys.onCameraUpdate(ctx, cfg, shakes, 1.0, dt);
    ctx.transform.eulerRot = {0.0, -179.0, 0.0}; // +2 deg turn right across seam
    sys.onCameraUpdate(ctx, cfg, shakes, 1.0 + dt, dt);
    assert(std::abs(sys.offsetTransform().eulerRot.z) < 0.05);

    // Vertical velocity below threshold (0.4 / 2.5 = 0.16) stays 0 (slime block bounce fix).
    sys.reset();
    ctx.transform.eulerRot = {0.0, 0.0, 0.0};
    ctx.velocity = {0.0, 0.10, 0.0}; // 0.10 * 2.5 = 0.25 < 0.4 -> target 0
    for (int i = 0; i < 30; ++i) {
        sys.onCameraUpdate(ctx, cfg, shakes, 2.0 + i * dt, dt);
    }
    assert(approx(sys.offsetTransform().eulerRot.x, 0.0, 1e-6));

    // Swimming context inverts strafing roll (-30.0) and triples forward pitch (21.0).
    sys.reset();
    cfg.general.contextTransitionSmoothing = 0.0; // instant context switch
    ctx.isSwimming = true;
    ctx.velocity = {-0.15, 0.0, 0.0};
    for (int i = 0; i < 60; ++i) {
        sys.onCameraUpdate(ctx, cfg, shakes, 5.0 + i * dt, dt);
    }
    // Target = -(-0.15) * (-30.0) = -4.5 deg.
    assert(sys.offsetTransform().eulerRot.z < -3.5);

    // Context transition damping is framerate-independent: 1 step of dt == 2 steps of dt/2.
    {
        co::ConfigData cfgCtx{};
        cfgCtx.general.contextTransitionSmoothing = 0.1;
        cfgCtx.general.cameraSwayIntensity        = 0.0;

        co::CameraSystem sys1{};
        co::CameraSystem sys2{};
        co::ScreenShakes sh1{};
        co::ScreenShakes sh2{};
        co::CameraContext cCtx{};
        cCtx.isSwimming = true;

        sys1.onCameraUpdate(cCtx, cfgCtx, sh1, 0.1, 0.1);
        sys2.onCameraUpdate(cCtx, cfgCtx, sh2, 0.05, 0.05);
        sys2.onCameraUpdate(cCtx, cfgCtx, sh2, 0.10, 0.05);
        assert(approx(
            sys1.activeContextConfig().strafingRollFactor,
            sys2.activeContextConfig().strafingRollFactor,
            1e-9
        ));
        assert(approx(
            sys1.activeContextConfig().cameraSmoothing,
            sys2.activeContextConfig().cameraSmoothing,
            1e-9
        ));
    }

    // enableInThirdPerson = false disables offsets in third-person.
    cfg.general.enableInThirdPerson = false;
    ctx.perspective = co::CameraContext::Perspective::THIRD_PERSON;
    sys.onCameraUpdate(ctx, cfg, shakes, 10.0, dt);
    out = ctx.transform;
    sys.modifyCameraTransform(out, shakes);
    assert(out.eulerRot == ctx.transform.eulerRot);
}

void testCameraSwayFadeInAndOut() {
    co::ConfigData cfg{};
    co::CameraSystem sys{};
    co::ScreenShakes shakes{};
    co::CameraContext ctx{};
    ctx.transform.eulerRot = {0.0, 0.0, 0.0};
    ctx.velocity = {0.0, 0.0, 0.0};

    const double dt = 1.0 / 60.0;
    double t = 0.0;
    // Initial frame records action -> sway starts at 0.
    sys.onCameraUpdate(ctx, cfg, shakes, t, dt);
    assert(approx(sys.offsetTransform().eulerRot.x, 0.0, 1e-9));

    // Idle for 6 seconds (> fadeInDelay + fadeInLength) -> sway becomes non-zero.
    double maxAbsSway = 0.0;
    for (int i = 0; i < 360; ++i) {
        t += dt;
        sys.onCameraUpdate(ctx, cfg, shakes, t, dt);
        maxAbsSway = std::max(maxAbsSway, std::abs(sys.offsetTransform().eulerRot.x));
        maxAbsSway = std::max(maxAbsSway, std::abs(sys.offsetTransform().eulerRot.y));
    }
    assert(maxAbsSway > 0.05);

    // Player action triggers fade-out -> after fadeOutLength (0.75s), sway returns to 0.
    for (int i = 0; i < 60; ++i) {
        t += dt;
        sys.notifyOfPlayerAction(t);
        sys.onCameraUpdate(ctx, cfg, shakes, t, dt);
    }
    assert(approx(sys.offsetTransform().eulerRot.x, 0.0, 1e-6));
    assert(approx(sys.offsetTransform().eulerRot.y, 0.0, 1e-6));
}

void testScreenShakesAndDedup() {
    co::ConfigData cfg{};
    co::ScreenShakes shakes{};
    co::CameraContext ctx{};
    ctx.transform.position = {10.0, 64.0, 10.0};

    // Positionless hand swing shake via recreateAndSet.
    uint64_t h1 = shakes.recreateAndSet(0, co::ScreenShakes::Params{0.5f, 10.0f, 0.5f, 0.5f}, 1.0);
    assert(h1 != 0);
    assert(shakes.activeCount() == 1);

    // Re-trigger reuses the same slot rather than leaking slots.
    uint64_t h2 = shakes.recreateAndSet(h1, co::ScreenShakes::Params{0.5f, 10.0f, 0.5f, 0.5f}, 1.1);
    assert(h2 == h1);
    assert(shakes.activeCount() == 1);

    // Active during duration -> produces non-zero offset.
    shakes.onCameraUpdate(ctx, cfg, 1.25);
    co::Transform tActive{};
    shakes.modifyCameraTransform(tActive);
    assert(co::length(tActive.eulerRot) > 0.0);

    // Expired after 1.1 + 0.5 = 1.6 -> auto-freed.
    shakes.onCameraUpdate(ctx, cfg, 1.7);
    assert(shakes.activeCount() == 0);

    // Explosion deduplication within 0.15s and 2.5m.
    uint64_t e1 = shakes.spawnExplosionDeduped({12.0, 64.0, 10.0}, 32.0f, 1.0f, 2.0f, 2.0);
    uint64_t e2 = shakes.spawnExplosionDeduped({12.5, 64.0, 10.0}, 32.0f, 1.0f, 2.0f, 2.05);
    assert(e1 != 0);
    assert(e2 == 0);
    assert(shakes.activeCount() == 1);

    // Far away explosion (> radius) contributes 0 intensity.
    shakes.clear();
    shakes.spawn(co::ScreenShakes::Params{1.0f, 10.0f, 1.0f, 2.0f, {1000.0, 64.0, 1000.0}}, 5.0);
    shakes.onCameraUpdate(ctx, cfg, 5.2);
    co::Transform tFar{};
    shakes.modifyCameraTransform(tFar);
    assert(approx(co::length(tFar.eulerRot), 0.0, 1e-9));
}

void testViewMatrixMath() {
    // 1) Round-trip pitch/yaw extraction across quadrants & zenith/nadir.
    const double testYaws[]   = {-179.0, -90.0, -35.0, 0.0, 45.0, 90.0, 135.0, 179.0};
    const double testPitches[] = {-89.5, -45.0, 0.0, 30.0, 89.5};
    for (double y : testYaws) {
        for (double p : testPitches) {
            const auto v = makeVanillaView(y, p, {123.4, 70.2, -55.8});
            double ep = 0.0, ey = 0.0;
            assert(co::extractPitchYawDeg(v, ep, ey));
            assert(approx(ep, p, 1e-4));
            assert(approx(co::MathUtils::wrapDiff(ey - y), 0.0, 1e-3));
        }
    }

    // 2) Zero offset leaves world & local matrices identical.
    const co::Vec3d camPos{42.5, 80.0, -19.25};
    const auto vWorld = makeVanillaView(37.0, 18.0, camPos);
    co::ViewMatrixRows outV{};
    co::CameraBasis outB{};
    assert(co::applyOffsetRotation(vWorld, true, 0.0, 0.0, 0.0, outV, outB));
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            assert(approx(outV.m[i][j], vWorld.m[i][j], 1e-9));
        }
    }

    // 3) Pure yaw/pitch offset matches directly constructed vanilla view at (yaw+dYaw, pitch+dPitch)
    //    AND keeps camPos fixed as the view origin (V * camPos == 0).
    assert(co::applyOffsetRotation(vWorld, true, 7.5, -12.0, 0.0, outV, outB));
    const auto expected = makeVanillaView(37.0 - 12.0, 18.0 + 7.5, camPos);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            assert(approx(outV.m[i][j], expected.m[i][j], 1e-9));
        }
    }

    // 4) Pure positive roll (+30 deg) at yaw=0, pitch=0 tilts camera clockwise (right tilt):
    //    forward stays +Z, right tilts down (-Y), up tilts right (-X), det = +1.
    const auto vZero = makeVanillaView(0.0, 0.0, {0.0, 0.0, 0.0});
    assert(co::applyOffsetRotation(vZero, false, 0.0, 0.0, 30.0, outV, outB));
    assert(approx(outB.forward.x, 0.0) && approx(outB.forward.y, 0.0) && approx(outB.forward.z, 1.0));
    assert(outB.right.y < -0.49 && outB.up.x < -0.49);
    assert(approx(co::length(outB.right), 1.0));
    assert(approx(co::length(outB.up), 1.0));
    assert(approx(co::dot(outB.right, outB.up), 0.0));
    assert(approx(co::dot(outB.right, outB.forward), 0.0));
    assert(approx(co::dot(outB.up, outB.forward), 0.0));

    // 5) World translation keeps camPos mapped to (0,0,0) under combined pitch+yaw+roll.
    assert(co::applyOffsetRotation(vWorld, true, 5.0, -8.0, 15.0, outV, outB));
    const double vx = outV.m[0][0] * camPos.x + outV.m[0][1] * camPos.y + outV.m[0][2] * camPos.z + outV.m[0][3];
    const double vy = outV.m[1][0] * camPos.x + outV.m[1][1] * camPos.y + outV.m[1][2] * camPos.z + outV.m[1][3];
    const double vz = outV.m[2][0] * camPos.x + outV.m[2][1] * camPos.y + outV.m[2][2] * camPos.z + outV.m[2][3];
    assert(approx(vx, 0.0, 1e-9) && approx(vy, 0.0, 1e-9) && approx(vz, 0.0, 1e-9));

    // 5b) Local-flagged view matrix with non-zero camera offset also keeps camera position fixed.
    const co::Vec3d localOffsetPos{3.25, 1.62, -4.5};
    const auto vLocalWithOffset = makeVanillaView(25.0, 10.0, localOffsetPos);
    //     Uses its own outputs so step 6 still compares against step 5's world-space result.
    co::ViewMatrixRows localV{};
    co::CameraBasis    localB{};
    assert(co::applyOffsetRotation(vLocalWithOffset, false, 4.0, -10.0, 12.0, localV, localB));
    const double lvx = localV.m[0][0] * localOffsetPos.x + localV.m[0][1] * localOffsetPos.y + localV.m[0][2] * localOffsetPos.z + localV.m[0][3];
    const double lvy = localV.m[1][0] * localOffsetPos.x + localV.m[1][1] * localOffsetPos.y + localV.m[1][2] * localOffsetPos.z + localV.m[1][3];
    const double lvz = localV.m[2][0] * localOffsetPos.x + localV.m[2][1] * localOffsetPos.y + localV.m[2][2] * localOffsetPos.z + localV.m[2][3];
    assert(approx(lvx, 0.0, 1e-9) && approx(lvy, 0.0, 1e-9) && approx(lvz, 0.0, 1e-9));

    // 6) Idempotent buildWorldViewMatrix matches applyOffsetRotation(world) bit-for-bit within fp tolerance.
    const auto idempotentWorld = co::buildWorldViewMatrix(camPos, outB);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            assert(approx(idempotentWorld.m[i][j], outV.m[i][j], 1e-9));
        }
    }
}

void testCommandsAndPresets() {
    // Key conversion round-trips
    assert(co::keyCodeFromName("none") == 0);
    assert(co::keyCodeFromName("F9") == 120);
    assert(co::keyNameFromCode(120) == "F9");
    assert(co::keyCodeFromName("f24") == 135);
    assert(co::keyCodeFromName("F0") == -1);
    assert(co::keyCodeFromName("g") == 'G');
    assert(co::isBindableMenuKey(120));
    assert(!co::isBindableMenuKey(0x1B)); // Escape reserved

    // Command parsing (/co, /cameraoverhaul, .co, subcommands, non-matching passthrough)
    assert(co::parseClientCommand("/say hello").kind == co::CommandKind::NotOurs);
    assert(co::parseClientCommand("hello world").kind == co::CommandKind::NotOurs);
    assert(co::parseClientCommand("/co").kind == co::CommandKind::OpenUi);
    assert(co::parseClientCommand("/CameraOverhaul").kind == co::CommandKind::OpenUi);
    assert(co::parseClientCommand(".co ui").kind == co::CommandKind::OpenUi);
    {
        auto c = co::parseClientCommand("/co off");
        assert(c.kind == co::CommandKind::SetEnabled && c.boolArg == false);
    }
    {
        auto c = co::parseClientCommand("/co on");
        assert(c.kind == co::CommandKind::SetEnabled && c.boolArg == true);
    }
    assert(co::parseClientCommand("/co toggle").kind == co::CommandKind::ToggleEnabled);
    assert(co::parseClientCommand("/co reload").kind == co::CommandKind::ReloadConfig);
    assert(co::parseClientCommand("/co preset pvp").kind == co::CommandKind::PresetPvp);
    assert(co::parseClientCommand("/co preset default").kind == co::CommandKind::PresetUpstream);
    {
        auto c = co::parseClientCommand("/co key F9");
        assert(c.kind == co::CommandKind::SetOpenKey && c.keyCodeArg == 120 && c.keyNameArg == "F9");
    }
    {
        auto c = co::parseClientCommand("/co key none");
        assert(c.kind == co::CommandKind::SetOpenKey && c.keyCodeArg == 0 && c.keyNameArg == "none");
    }
    assert(co::parseClientCommand("/co key bogus").kind == co::CommandKind::InvalidUsage);

    // Presets & [client] TOML round-trip
    co::ConfigData cfg{};
    assert(!cfg.isPvpNoSmoothingActive());
    assert(cfg.client.openMenuKey == "none");
    assert(cfg.client.autoReloadConfig == true);

    cfg.client.openMenuKey      = "F9";
    cfg.client.autoReloadConfig = false;
    co::ConfigData::applyPvpNoSmoothingPreset(cfg);
    assert(cfg.isPvpNoSmoothingActive());
    assert(approx(cfg.sprinting.cameraSmoothing, 0.0));
    assert(approx(cfg.swimming.cameraSmoothing, 0.0));

    const std::string toml = co::serializeConfigToml(cfg);
    assert(toml.find("[client]") != std::string::npos);
    const auto reparsed = co::parseConfigToml(toml);
    assert(reparsed.ok);
    assert(reparsed.config.client.openMenuKey == "F9");
    assert(reparsed.config.client.autoReloadConfig == false);
    assert(reparsed.config.isPvpNoSmoothingActive());

    co::ConfigData::applyUpstreamDefaultPreset(cfg);
    assert(!cfg.isPvpNoSmoothingActive());
    assert(approx(cfg.sprinting.cameraSmoothing, 0.6));
    assert(cfg.client.openMenuKey == "F9"); // Preserves client keybind
}

void testThirdPersonOrbitMath() {
    // Construct a vanilla third-person camera at yaw=35, pitch=18 (local pass: t0=(0,0,0), world pass: wcPos=(10,70,-20)).
    const double yawDeg   = 35.0;
    const double pitchDeg = 18.0;
    const double yRad = yawDeg * co::MathUtils::DEG_TO_RAD_D;
    const double pRad = pitchDeg * co::MathUtils::DEG_TO_RAD_D;

    const co::Vec3d fwd0{-std::sin(yRad) * std::cos(pRad), -std::sin(pRad), std::cos(yRad) * std::cos(pRad)};
    const co::Vec3d worldUp{0.0, 1.0, 0.0};
    const co::Vec3d r0Raw  = co::cross(fwd0, worldUp);
    const co::Vec3d right0 = r0Raw * (1.0 / co::length(r0Raw));
    const co::Vec3d up0    = co::cross(right0, fwd0);

    const co::CameraBasis b0{right0, up0, fwd0};
    const co::ViewMatrixRows localVanilla = co::buildWorldViewMatrix({0.0, 0.0, 0.0}, b0);
    const co::Vec3d wcPos0{10.0, 70.0, -20.0};
    const co::ViewMatrixRows worldVanilla = co::buildWorldViewMatrix(wcPos0, b0);

    const double D = 4.0;
    const double dPitch = 9.5;
    const double dYaw   = -22.0;
    const double dRoll  = 11.0;

    co::ViewMatrixRows newLocal{};
    co::CameraBasis    newLocalBasis{};
    co::Vec3d          deltaCam{};
    assert(co::applyOffsetRotationWithOrbit(localVanilla, dPitch, dYaw, dRoll, D, newLocal, newLocalBasis, &deltaCam));

    // Pivot P in local space is +D * fwd0. Under newLocal it must project to exact (0, 0, -D) (dead center).
    const co::Vec3d pivotLocal = fwd0 * D;
    const double vx = newLocal.m[0][0] * pivotLocal.x + newLocal.m[0][1] * pivotLocal.y + newLocal.m[0][2] * pivotLocal.z + newLocal.m[0][3];
    const double vy = newLocal.m[1][0] * pivotLocal.x + newLocal.m[1][1] * pivotLocal.y + newLocal.m[1][2] * pivotLocal.z + newLocal.m[1][3];
    const double vz = newLocal.m[2][0] * pivotLocal.x + newLocal.m[2][1] * pivotLocal.y + newLocal.m[2][2] * pivotLocal.z + newLocal.m[2][3];
    assert(approx(vx, 0.0, 1e-11));
    assert(approx(vy, 0.0, 1e-11));
    assert(approx(vz, -D, 1e-11));

    // Distance from orbited camera (deltaCam) to pivot must remain D exactly.
    assert(approx(co::length(pivotLocal - deltaCam), D, 1e-11));

    // World-space view matrix built at wcPos0 + deltaCam must match local view matrix for any world point W.
    const co::ViewMatrixRows newWorld = co::buildWorldViewMatrix(wcPos0 + deltaCam, newLocalBasis);
    const co::Vec3d worldPt{13.5, 72.25, -16.75};
    const co::Vec3d relPt = worldPt - wcPos0;
    for (int row = 0; row < 3; ++row) {
        const double vLoc = newLocal.m[row][0] * relPt.x + newLocal.m[row][1] * relPt.y + newLocal.m[row][2] * relPt.z + newLocal.m[row][3];
        const double vWld = newWorld.m[row][0] * worldPt.x + newWorld.m[row][1] * worldPt.y + newWorld.m[row][2] * worldPt.z + newWorld.m[row][3];
        assert(approx(vLoc, vWld, 1e-10));
    }

    // Also verify world-space direct orbit produces identical matrix.
    co::ViewMatrixRows newWorldDirect{};
    co::CameraBasis    newWorldDirectBasis{};
    co::Vec3d          deltaCamWorld{};
    assert(co::applyOffsetRotationWithOrbit(worldVanilla, dPitch, dYaw, dRoll, D, newWorldDirect, newWorldDirectBasis, &deltaCamWorld));
    assert(approx(deltaCamWorld.x, deltaCam.x, 1e-11));
    assert(approx(deltaCamWorld.y, deltaCam.y, 1e-11));
    assert(approx(deltaCamWorld.z, deltaCam.z, 1e-11));
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            assert(approx(newWorldDirect.m[r][c], newWorld.m[r][c], 1e-10));
        }
    }

    // Pure roll (dPitch = dYaw = 0) must keep deltaCam == (0, 0, 0).
    co::ViewMatrixRows rollOnly{};
    co::CameraBasis    rollBasis{};
    co::Vec3d          rollDelta{};
    assert(co::applyOffsetRotationWithOrbit(localVanilla, 0.0, 0.0, 14.0, D, rollOnly, rollBasis, &rollDelta));
    assert(approx(co::length(rollDelta), 0.0, 1e-12));
}

} // namespace

int main(int argc, char** argv) {
    testMathUtils();
    testSimplexNoise();
    testConfigDefaultsAndTomlRoundTrip();
    testForwardRelativeVelocityAndCameraEffects();
    testCameraSwayFadeInAndOut();
    testScreenShakesAndDedup();
    testViewMatrixMath();
    testCommandsAndPresets();
    testThirdPersonOrbitMath();
    if (argc == 3 && std::strcmp(argv[1], "--write-default-config") == 0) {
        const std::string toml = co::serializeConfigToml(co::ConfigData{});
        std::ofstream out(argv[2], std::ios::binary | std::ios::trunc);
        assert(static_cast<bool>(out));
        out.write(toml.data(), static_cast<std::streamsize>(toml.size()));
        assert(static_cast<bool>(out));
    }
    std::puts("All CameraOverhaul core tests passed!");
    return 0;
}
