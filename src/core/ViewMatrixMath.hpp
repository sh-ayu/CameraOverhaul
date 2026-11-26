// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <cmath>
#include "MathUtils.hpp"
#include "Transform.hpp"

namespace co {

// Pure double-precision view-matrix math matching Bedrock's column-major
// mce::Camera layout (m[col][row]):
//   row 0 = (right.x,    right.y,    right.z,    tx)
//   row 1 = (up.x,       up.y,       up.z,       ty)
//   row 2 = (-forward.x, -forward.y, -forward.z, tz)
//   row 3 = (0,          0,          0,          1 )
//
// Angle conventions (matching Minecraft Java & Bedrock):
//   * Right-handed world, +Y up.
//   * yaw = 0 faces +Z, yaw = +90 faces -X (turning right increases yaw).
//   * pitch > 0 looks down (-Y), pitch < 0 looks up (+Y), clamped [-90, +90].
//   * roll > 0 tilts the camera clockwise (right-hand tilt; view +Y rotates toward -X).
struct ViewMatrixRows {
    double m[4][4]{
        {1.0, 0.0, 0.0, 0.0},
        {0.0, 1.0, 0.0, 0.0},
        {0.0, 0.0, 1.0, 0.0},
        {0.0, 0.0, 0.0, 1.0},
    };
};

struct CameraBasis {
    Vec3d right{};
    Vec3d up{};
    Vec3d forward{};
};

inline bool extractBasis(ViewMatrixRows const& view, CameraBasis& out) noexcept {
    const Vec3d r{view.m[0][0], view.m[0][1], view.m[0][2]};
    const Vec3d u{view.m[1][0], view.m[1][1], view.m[1][2]};
    const Vec3d f{-view.m[2][0], -view.m[2][1], -view.m[2][2]};
    if (!r.isFinite() || !u.isFinite() || !f.isFinite()) return false;
    const double lr = length(r);
    const double lu = length(u);
    const double lf = length(f);
    if (!(lr > 1e-6) || !(lu > 1e-6) || !(lf > 1e-6)) return false;
    out.right   = r * (1.0 / lr);
    out.up      = u * (1.0 / lu);
    out.forward = f * (1.0 / lf);
    return true;
}

// Extract vanilla camera pitch (xRot, +down) and yaw (yRot, 0=+Z, +90=-X) in degrees.
inline bool extractPitchYawDeg(ViewMatrixRows const& view, double& outPitchDeg, double& outYawDeg) noexcept {
    CameraBasis b{};
    if (!extractBasis(view, b)) return false;

    const double sinPitch = MathUtils::clamp(-b.forward.y, -1.0, 1.0);
    const double pitchDeg = std::asin(sinPitch) * MathUtils::RAD_TO_DEG_D;

    const double horizLen = std::hypot(b.forward.x, b.forward.z);
    double yawDeg = 0.0;
    if (horizLen > 1e-5) {
        yawDeg = std::atan2(-b.forward.x, b.forward.z) * MathUtils::RAD_TO_DEG_D;
    } else {
        // Near zenith/nadir: recover yaw stably from right = (-cos(yaw), 0, -sin(yaw)).
        yawDeg = std::atan2(-b.right.z, -b.right.x) * MathUtils::RAD_TO_DEG_D;
    }

    if (!std::isfinite(pitchDeg) || !std::isfinite(yawDeg)) return false;
    outPitchDeg = pitchDeg;
    outYawDeg   = yawDeg;
    return true;
}

// Build a world-space view matrix idempotently from an orthonormal camera basis and world camera position.
inline ViewMatrixRows buildWorldViewMatrix(Vec3d const& camPos, CameraBasis const& b) noexcept {
    ViewMatrixRows res{};
    res.m[0][0] = b.right.x;    res.m[0][1] = b.right.y;    res.m[0][2] = b.right.z;    res.m[0][3] = -dot(b.right, camPos);
    res.m[1][0] = b.up.x;       res.m[1][1] = b.up.y;       res.m[1][2] = b.up.z;       res.m[1][3] = -dot(b.up, camPos);
    res.m[2][0] = -b.forward.x; res.m[2][1] = -b.forward.y; res.m[2][2] = -b.forward.z; res.m[2][3] =  dot(b.forward, camPos);
    res.m[3][0] = 0.0;          res.m[3][1] = 0.0;          res.m[3][2] = 0.0;          res.m[3][3] = 1.0;
    return res;
}

inline void mul3x3(double const a[3][3], double const b[3][3], double out[3][3]) noexcept {
    double tmp[3][3]{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            tmp[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) out[i][j] = tmp[i][j];
    }
}

// Applies CameraOverhaul's relative rotation offsets (dPitchDeg, dYawDeg, dRollDeg)
// onto a vanilla view matrix:
//   R_new = Rz(+dRoll) * Rx(+dPitch) * R_vanilla * Ry(+dYaw)
//
// Translation / Orbit semantics:
//   * First person (orbitDistance <= 0):
//       Preserves the camera's exact fixed point p0 = -R_vanilla^T * t0
//       (t_new = -R_new * p0), so the camera rotates in place with zero position shift.
//   * Third person (orbitDistance > 0, both back and front/reverse views):
//       Matches upstream CameraMixin.java, which applies (dPitch, dYaw) BEFORE pulling
//       the camera back by distance D along -forward.
//       Pivot P = p0 + D * forward0 stays fixed at view-space (0, 0, -D) (dead center
//       on screen), while the camera orbits to p_new = P - D * forward_new = p0 + deltaCam,
//       where deltaCam = D * (forward0 - forward_new) and t_new = -R_new * p_new.
//       Roll (Rz) rotates around forward_new and does not affect forward_new or deltaCam.
inline bool applyOffsetRotationWithOrbit(
    ViewMatrixRows const& vanilla,
    double                dPitchDeg,
    double                dYawDeg,
    double                dRollDeg,
    double                orbitDistance,
    ViewMatrixRows&       outView,
    CameraBasis&          outBasis,
    Vec3d*                outDeltaCam = nullptr
) noexcept {
    if (!std::isfinite(dPitchDeg) || !std::isfinite(dYawDeg) || !std::isfinite(dRollDeg) ||
        !std::isfinite(orbitDistance)) {
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            if (!std::isfinite(vanilla.m[i][j])) return false;
        }
    }

    double r0[3][3]{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r0[i][j] = vanilla.m[i][j];
    }
    const Vec3d t0{vanilla.m[0][3], vanilla.m[1][3], vanilla.m[2][3]};

    CameraBasis oldBasis{};
    if (!extractBasis(vanilla, oldBasis)) return false;

    const double rxRad = dPitchDeg * MathUtils::DEG_TO_RAD_D;
    const double ryRad = dYawDeg   * MathUtils::DEG_TO_RAD_D;
    const double rzRad = dRollDeg  * MathUtils::DEG_TO_RAD_D;

    const double cx = std::cos(rxRad), sx = std::sin(rxRad);
    const double cy = std::cos(ryRad), sy = std::sin(ryRad);
    const double cz = std::cos(rzRad), sz = std::sin(rzRad);

    const double Rx[3][3] = {
        {1.0, 0.0, 0.0},
        {0.0, cx,  -sx},
        {0.0, sx,  cx },
    };
    const double Ry[3][3] = {
        {cy,  0.0, sy },
        {0.0, 1.0, 0.0},
        {-sy, 0.0, cy },
    };
    const double Rz[3][3] = {
        {cz,  -sz, 0.0},
        {sz,  cz,  0.0},
        {0.0, 0.0, 1.0},
    };

    double leftRot[3][3]{};
    mul3x3(Rz, Rx, leftRot);

    double rTemp[3][3]{};
    mul3x3(leftRot, r0, rTemp);

    double rNew[3][3]{};
    mul3x3(rTemp, Ry, rNew);

    ViewMatrixRows res{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) res.m[i][j] = rNew[i][j];
    }
    res.m[3][0] = 0.0;
    res.m[3][1] = 0.0;
    res.m[3][2] = 0.0;
    res.m[3][3] = 1.0;

    CameraBasis b{};
    if (!extractBasis(res, b)) return false;

    // Recover vanilla camera position p0 = -R0^T * t0.
    Vec3d p0{};
    if (dot(t0, t0) > 0.0) {
        p0 = {
            -(r0[0][0] * t0.x + r0[1][0] * t0.y + r0[2][0] * t0.z),
            -(r0[0][1] * t0.x + r0[1][1] * t0.y + r0[2][1] * t0.z),
            -(r0[0][2] * t0.x + r0[1][2] * t0.y + r0[2][2] * t0.z),
        };
    }

    // In third person (orbitDistance > 0), orbit around P = p0 + D * forward0:
    // pNew = P - D * forwardNew = p0 + D * (forward0 - forwardNew).
    Vec3d deltaCam{};
    if (orbitDistance > 0.0) {
        deltaCam = (oldBasis.forward - b.forward) * orbitDistance;
    }
    const Vec3d pNew = p0 + deltaCam;

    Vec3d tNew{};
    if (dot(pNew, pNew) > 0.0) {
        tNew = {
            -(rNew[0][0] * pNew.x + rNew[0][1] * pNew.y + rNew[0][2] * pNew.z),
            -(rNew[1][0] * pNew.x + rNew[1][1] * pNew.y + rNew[1][2] * pNew.z),
            -(rNew[2][0] * pNew.x + rNew[2][1] * pNew.y + rNew[2][2] * pNew.z),
        };
    }

    res.m[0][3] = tNew.x;
    res.m[1][3] = tNew.y;
    res.m[2][3] = tNew.z;

    outView  = res;
    outBasis = b;
    if (outDeltaCam) *outDeltaCam = deltaCam;
    return true;
}

inline bool applyOffsetRotation(
    ViewMatrixRows const& vanilla,
    bool                  /*isWorldSpace*/,
    double                dPitchDeg,
    double                dYawDeg,
    double                dRollDeg,
    ViewMatrixRows&       outView,
    CameraBasis&          outBasis
) noexcept {
    return applyOffsetRotationWithOrbit(vanilla, dPitchDeg, dYawDeg, dRollDeg, 0.0, outView, outBasis, nullptr);
}

} // namespace co
