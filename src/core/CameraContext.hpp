// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include "Transform.hpp"

namespace co {

struct CameraContext {
    enum class Perspective {
        FIRST_PERSON         = 0,
        THIRD_PERSON         = 1,
        THIRD_PERSON_REVERSE = 2,
    };

    bool        isSwimming      = false;
    bool        isFlying        = false;
    bool        isSprinting     = false;
    bool        isRiding        = false;
    bool        isRidingMount   = false;
    bool        isRidingVehicle = false;
    Vec3d       velocity{};
    Perspective perspective     = Perspective::FIRST_PERSON;
    Transform   transform{};

    inline Vec3d getForwardRelativeVelocity() const noexcept {
        const Vec2d temp = VectorUtils::rotate(Vec2d{velocity.x, velocity.z}, 360.0 - transform.eulerRot.y);
        return Vec3d{temp.x, velocity.y, temp.y};
    }
};

} // namespace co
