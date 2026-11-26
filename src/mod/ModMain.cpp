// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include <ll/api/mod/RegisterHelper.h>

#include "CameraOverhaulMod.h"

namespace comod {

struct ModEntry {
    bool load() {
        auto self = ll::mod::NativeMod::current();
        CameraOverhaulMod::getInstance().setSelfWeak(self);
        return CameraOverhaulMod::getInstance().load();
    }

    bool enable() { return CameraOverhaulMod::getInstance().enable(); }
    bool disable() { return CameraOverhaulMod::getInstance().disable(); }
};

ModEntry entry;

} // namespace comod

LL_REGISTER_MOD(comod::ModEntry, comod::entry)
