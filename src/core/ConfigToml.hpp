// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <string>
#include <string_view>
#include "ConfigData.hpp"

namespace co {

struct ConfigParseResult {
    ConfigData  config{};
    bool        ok              = true;
    bool        resetForVersion = false;
    bool        missingKeys     = false;
    std::string notes{};
};

// Parses upstream-compatible cameraoverhaul.toml text into ConfigData.
// Missing keys stay at defaults; version < CONFIG_VERSION triggers a reset to defaults (matching upstream).
ConfigParseResult parseConfigToml(std::string_view text) noexcept;

// Serializes ConfigData to upstream-compatible commented cameraoverhaul.toml.
std::string serializeConfigToml(ConfigData const& current) noexcept;

} // namespace co
