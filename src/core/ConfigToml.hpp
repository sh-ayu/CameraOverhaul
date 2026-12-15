// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include "ConfigData.hpp"

namespace co {

struct ConfigParseResult {
    ConfigData  config{};
    bool        ok              = true;
    bool        resetForVersion = false;
    bool        missingKeys     = false;
    // One bit per known key (same layout as the parser's key mask) whose value was present but
    // unparsable. Those fields are left at their defaults in `config`; see restoreInvalidKeys().
    uint64_t    invalidKeysMask = 0;
    std::string notes{};
};

// Parses upstream-compatible cameraoverhaul.toml text into ConfigData.
// Missing keys stay at defaults; version < CONFIG_VERSION triggers a reset to defaults (matching upstream).
ConfigParseResult parseConfigToml(std::string_view text) noexcept;

// Copies every field flagged in `invalidKeysMask` from `previous` into `dst`, so that a hot reload
// keeps the last good value of a mistyped key instead of silently falling back to its default.
void restoreInvalidKeys(ConfigData& dst, ConfigData const& previous, uint64_t invalidKeysMask) noexcept;

// Serializes ConfigData to upstream-compatible commented cameraoverhaul.toml.
std::string serializeConfigToml(ConfigData const& current) noexcept;

} // namespace co
