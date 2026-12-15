// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include "ConfigToml.hpp"
#include "CommandParser.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <sstream>

namespace co {
namespace {

std::string_view trim(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

std::string_view stripComment(std::string_view line) noexcept {
    const size_t pos = line.find('#');
    if (pos != std::string_view::npos) {
        line = line.substr(0, pos);
    }
    return trim(line);
}

bool parseBool(std::string_view sv, bool& out) noexcept {
    if (sv == "true") {
        out = true;
        return true;
    }
    if (sv == "false") {
        out = false;
        return true;
    }
    return false;
}

bool parseInt(std::string_view sv, int& out) noexcept {
    if (sv.empty()) return false;
    int value = 0;
    auto const res = std::from_chars(sv.data(), sv.data() + sv.size(), value);
    if (res.ec != std::errc{} || res.ptr != sv.data() + sv.size()) return false;
    out = value;
    return true;
}

bool parseDouble(std::string_view sv, double& out) noexcept {
    if (sv.empty()) return false;
    try {
        std::istringstream iss{std::string(sv)};
        iss.imbue(std::locale::classic());
        double v = 0.0;
        if (!(iss >> v)) return false;
        if (iss.peek() != std::char_traits<char>::eof()) return false;
        if (!std::isfinite(v)) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

void appendNote(std::string& notes, std::string_view msg) {
    if (notes.size() > 512) return;
    if (!notes.empty()) notes += "; ";
    notes.append(msg);
}

std::string formatDouble(double v) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::setprecision(15) << v;
    std::string s = oss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos && s.find('E') == std::string::npos) {
        s += ".0";
    }
    return s;
}

void writeFieldBool(std::ostringstream& out, int indent, char const* desc, bool defVal, char const* key, bool curVal) {
    auto ind = [&]() {
        for (int i = 0; i < indent; ++i) out << '\t';
    };
    ind(); out << "# " << desc << "\r\n";
    ind(); out << "# Default: " << (defVal ? "true" : "false") << "\r\n";
    ind(); out << key << " = " << (curVal ? "true" : "false") << "\r\n";
}

void writeFieldInt(std::ostringstream& out, int indent, char const* desc, int defVal, char const* key, int curVal) {
    auto ind = [&]() {
        for (int i = 0; i < indent; ++i) out << '\t';
    };
    ind(); out << "# " << desc << "\r\n";
    ind(); out << "# Default: " << defVal << "\r\n";
    ind(); out << key << " = " << curVal << "\r\n";
}

void writeFieldDouble(std::ostringstream& out, int indent, char const* desc, double defVal, char const* key, double curVal) {
    auto ind = [&]() {
        for (int i = 0; i < indent; ++i) out << '\t';
    };
    ind(); out << "# " << desc << "\r\n";
    ind(); out << "# Default: " << formatDouble(defVal) << "\r\n";
    ind(); out << key << " = " << formatDouble(curVal) << "\r\n";
}

void writeFieldString(
    std::ostringstream& out,
    int                 indent,
    char const*         desc,
    std::string_view    defVal,
    char const*         key,
    std::string_view    curVal
) {
    auto ind = [&]() {
        for (int i = 0; i < indent; ++i) out << '\t';
    };
    ind(); out << "# " << desc << "\r\n";
    ind(); out << "# Default: \"" << defVal << "\"\r\n";
    ind(); out << key << " = \"" << curVal << "\"\r\n";
}

void writeContextualSection(
    std::ostringstream&           out,
    char const*                   sectionName,
    ConfigData::Contextual const& cur,
    ConfigData::Contextual const& def
) {
    out << "\r\n[" << sectionName << "]\r\n\r\n";
    writeFieldDouble(out, 1,
        "Strength of the camera roll rotation caused by strafing, or sideway horizontal velocity.",
        def.strafingRollFactor, "strafingRollFactor", cur.strafingRollFactor);
    writeFieldDouble(out, 1,
        "Strength of camera pitch rotations caused by moving forward or backwards.",
        def.forwardVelocityPitchFactor, "forwardVelocityPitchFactor", cur.forwardVelocityPitchFactor);
    writeFieldDouble(out, 1,
        "Strength of camera pitch rotations caused by vertical velocity.",
        def.verticalVelocityPitchFactor, "verticalVelocityPitchFactor", cur.verticalVelocityPitchFactor);
    writeFieldDouble(out, 1,
        "Smoothness of camera pitch & roll rotations caused by moving horizontally.",
        def.horizontalVelocitySmoothingFactor, "horizontalVelocitySmoothingFactor", cur.horizontalVelocitySmoothingFactor);
    writeFieldDouble(out, 1,
        "Smoothness of camera pitch rotations caused by moving vertically.",
        def.verticalVelocitySmoothingFactor, "verticalVelocitySmoothingFactor", cur.verticalVelocitySmoothingFactor);
    writeFieldDouble(out, 1,
        "Controls global interpolation of the camera's pitch & yaw. Does not affect gameplay (aim).",
        def.cameraSmoothing, "cameraSmoothing", cur.cameraSmoothing);
}

int applyContextualKey(
    ConfigData::Contextual& ctx,
    std::string_view        key,
    std::string_view        val,
    std::string&            notes,
    int&                    invalidIdx
) {
    double d = 0.0;
    invalidIdx = -1;
    if (key == "strafingRollFactor") {
        if (parseDouble(val, d)) { ctx.strafingRollFactor = d; return 0; }
        appendNote(notes, "invalid strafingRollFactor");
        invalidIdx = 0;
        return -1;
    }
    if (key == "forwardVelocityPitchFactor") {
        if (parseDouble(val, d)) { ctx.forwardVelocityPitchFactor = d; return 1; }
        appendNote(notes, "invalid forwardVelocityPitchFactor");
        invalidIdx = 1;
        return -1;
    }
    if (key == "verticalVelocityPitchFactor") {
        if (parseDouble(val, d)) { ctx.verticalVelocityPitchFactor = d; return 2; }
        appendNote(notes, "invalid verticalVelocityPitchFactor");
        invalidIdx = 2;
        return -1;
    }
    if (key == "horizontalVelocitySmoothingFactor") {
        if (parseDouble(val, d)) { ctx.horizontalVelocitySmoothingFactor = d; return 3; }
        appendNote(notes, "invalid horizontalVelocitySmoothingFactor");
        invalidIdx = 3;
        return -1;
    }
    if (key == "verticalVelocitySmoothingFactor") {
        if (parseDouble(val, d)) { ctx.verticalVelocitySmoothingFactor = d; return 4; }
        appendNote(notes, "invalid verticalVelocitySmoothingFactor");
        invalidIdx = 4;
        return -1;
    }
    if (key == "cameraSmoothing") {
        if (parseDouble(val, d)) { ctx.cameraSmoothing = d; return 5; }
        appendNote(notes, "invalid cameraSmoothing");
        invalidIdx = 5;
        return -1;
    }
    return -1;
}

} // namespace

ConfigParseResult parseConfigToml(std::string_view text) noexcept {
    ConfigParseResult res{};
    try {
        // Strip UTF-8 BOM if present.
        if (text.size() >= 3 &&
            static_cast<unsigned char>(text[0]) == 0xEF &&
            static_cast<unsigned char>(text[1]) == 0xBB &&
            static_cast<unsigned char>(text[2]) == 0xBF) {
            text.remove_prefix(3);
        }

        // Bitmask over all 55 known keys (1 root + 16 general + 6*6 contextual + 2 client).
        constexpr uint64_t kAllKnownKeysMask = (1ull << 55) - 1ull;
        uint64_t           seenKeysMask      = 0ull;
        auto               markKey           = [&](int bit) noexcept {
            if (bit >= 0 && bit < 55) {
                seenKeysMask |= (1ull << bit);
            }
        };

        auto markInvalid = [&](int bit) noexcept {
            if (bit >= 0 && bit < 55) {
                res.invalidKeysMask |= (1ull << bit);
            }
        };

        std::string section;
        bool sawVersion = false;
        int  parsedVersion = 0;

        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string_view::npos) end = text.size();
            std::string_view rawLine = text.substr(pos, end - pos);
            pos = (end < text.size()) ? (end + 1) : text.size();

            std::string_view line = stripComment(rawLine);
            if (line.empty()) continue;

            if (line.front() == '[' && line.back() == ']') {
                section = std::string(trim(line.substr(1, line.size() - 2)));
                continue;
            }

            const size_t eq = line.find('=');
            if (eq == std::string_view::npos) {
                res.ok = false;
                appendNote(res.notes, "malformed line");
                continue;
            }

            const std::string_view key = trim(line.substr(0, eq));
            const std::string_view val = trim(line.substr(eq + 1));

            if (section.empty()) {
                if (key == "configVersion") {
                    if (parseInt(val, parsedVersion)) {
                        sawVersion               = true;
                        res.config.configVersion = parsedVersion;
                        markKey(0);
                    } else {
                        appendNote(res.notes, "invalid configVersion");
                    }
                }
            } else if (section == "general") {
                bool   b = false;
                double d = 0.0;
                if (key == "enabled") {
                    if (parseBool(val, b)) { res.config.general.enabled = b; markKey(1); }
                    else { appendNote(res.notes, "invalid enabled"); markInvalid(1); }
                } else if (key == "enableInThirdPerson") {
                    if (parseBool(val, b)) { res.config.general.enableInThirdPerson = b; markKey(2); }
                    else { appendNote(res.notes, "invalid enableInThirdPerson"); markInvalid(2); }
                } else if (key == "contextTransitionSmoothing") {
                    if (parseDouble(val, d)) { res.config.general.contextTransitionSmoothing = d; markKey(3); }
                    else { appendNote(res.notes, "invalid contextTransitionSmoothing"); markInvalid(3); }
                } else if (key == "turningRollAccumulation") {
                    if (parseDouble(val, d)) { res.config.general.turningRollAccumulation = d; markKey(4); }
                    else { appendNote(res.notes, "invalid turningRollAccumulation"); markInvalid(4); }
                } else if (key == "turningRollIntensity") {
                    if (parseDouble(val, d)) { res.config.general.turningRollIntensity = d; markKey(5); }
                    else { appendNote(res.notes, "invalid turningRollIntensity"); markInvalid(5); }
                } else if (key == "turningRollSmoothing") {
                    if (parseDouble(val, d)) { res.config.general.turningRollSmoothing = d; markKey(6); }
                    else { appendNote(res.notes, "invalid turningRollSmoothing"); markInvalid(6); }
                } else if (key == "cameraSwayIntensity") {
                    if (parseDouble(val, d)) { res.config.general.cameraSwayIntensity = d; markKey(7); }
                    else { appendNote(res.notes, "invalid cameraSwayIntensity"); markInvalid(7); }
                } else if (key == "cameraSwayFrequency") {
                    if (parseDouble(val, d)) { res.config.general.cameraSwayFrequency = d; markKey(8); }
                    else { appendNote(res.notes, "invalid cameraSwayFrequency"); markInvalid(8); }
                } else if (key == "cameraSwayFadeInDelay") {
                    if (parseDouble(val, d)) { res.config.general.cameraSwayFadeInDelay = d; markKey(9); }
                    else { appendNote(res.notes, "invalid cameraSwayFadeInDelay"); markInvalid(9); }
                } else if (key == "cameraSwayFadeInLength") {
                    if (parseDouble(val, d)) { res.config.general.cameraSwayFadeInLength = d; markKey(10); }
                    else { appendNote(res.notes, "invalid cameraSwayFadeInLength"); markInvalid(10); }
                } else if (key == "cameraSwayFadeOutLength") {
                    if (parseDouble(val, d)) { res.config.general.cameraSwayFadeOutLength = d; markKey(11); }
                    else { appendNote(res.notes, "invalid cameraSwayFadeOutLength"); markInvalid(11); }
                } else if (key == "screenShakesMaxIntensity") {
                    if (parseDouble(val, d)) { res.config.general.screenShakesMaxIntensity = d; markKey(12); }
                    else { appendNote(res.notes, "invalid screenShakesMaxIntensity"); markInvalid(12); }
                } else if (key == "screenShakesMaxFrequency") {
                    if (parseDouble(val, d)) { res.config.general.screenShakesMaxFrequency = d; markKey(13); }
                    else { appendNote(res.notes, "invalid screenShakesMaxFrequency"); markInvalid(13); }
                } else if (key == "explosionTrauma") {
                    if (parseDouble(val, d)) { res.config.general.explosionTrauma = d; markKey(14); }
                    else { appendNote(res.notes, "invalid explosionTrauma"); markInvalid(14); }
                } else if (key == "thunderTrauma") {
                    if (parseDouble(val, d)) { res.config.general.thunderTrauma = d; markKey(15); }
                    else { appendNote(res.notes, "invalid thunderTrauma"); markInvalid(15); }
                } else if (key == "handSwingTrauma") {
                    if (parseDouble(val, d)) { res.config.general.handSwingTrauma = d; markKey(16); }
                    else { appendNote(res.notes, "invalid handSwingTrauma"); markInvalid(16); }
                }
            } else if (section == "walking") {
                int bad = -1;
                int idx = applyContextualKey(res.config.walking, key, val, res.notes, bad);
                if (idx >= 0) markKey(17 + idx);
                if (bad >= 0) markInvalid(17 + bad);
            } else if (section == "sprinting") {
                int bad = -1;
                int idx = applyContextualKey(res.config.sprinting, key, val, res.notes, bad);
                if (idx >= 0) markKey(23 + idx);
                if (bad >= 0) markInvalid(23 + bad);
            } else if (section == "swimming") {
                int bad = -1;
                int idx = applyContextualKey(res.config.swimming, key, val, res.notes, bad);
                if (idx >= 0) markKey(29 + idx);
                if (bad >= 0) markInvalid(29 + bad);
            } else if (section == "flying") {
                int bad = -1;
                int idx = applyContextualKey(res.config.flying, key, val, res.notes, bad);
                if (idx >= 0) markKey(35 + idx);
                if (bad >= 0) markInvalid(35 + bad);
            } else if (section == "mounts") {
                int bad = -1;
                int idx = applyContextualKey(res.config.mounts, key, val, res.notes, bad);
                if (idx >= 0) markKey(41 + idx);
                if (bad >= 0) markInvalid(41 + bad);
            } else if (section == "vehicles") {
                int bad = -1;
                int idx = applyContextualKey(res.config.vehicles, key, val, res.notes, bad);
                if (idx >= 0) markKey(47 + idx);
                if (bad >= 0) markInvalid(47 + bad);
            } else if (section == "client") {
                bool b = false;
                if (key == "openMenuKey") {
                    int const vk = keyCodeFromName(val);
                    if (vk >= 0) { res.config.client.openMenuKey = keyNameFromCode(vk); markKey(53); }
                    else { appendNote(res.notes, "invalid openMenuKey"); markInvalid(53); }
                } else if (key == "autoReloadConfig") {
                    if (parseBool(val, b)) { res.config.client.autoReloadConfig = b; markKey(54); }
                    else { appendNote(res.notes, "invalid autoReloadConfig"); markInvalid(54); }
                }
            }
        }

        if (sawVersion && parsedVersion < ConfigData::CONFIG_VERSION) {
            res.config          = ConfigData{};
            res.resetForVersion = true;
            res.invalidKeysMask = 0ull; // everything is reset to defaults anyway (upstream behaviour)
            appendNote(res.notes, "resetting configuration due to version change");
        }
        res.missingKeys          = (seenKeysMask != kAllKnownKeysMask);
        res.config.configVersion = ConfigData::CONFIG_VERSION;
    } catch (...) {
        res.config = ConfigData{};
        res.ok     = false;
    }
    return res;
}

void restoreInvalidKeys(ConfigData& dst, ConfigData const& previous, uint64_t invalidKeysMask) noexcept {
    auto has = [&](int bit) noexcept { return (invalidKeysMask >> bit) & 1ull; };
    auto& g  = dst.general;
    auto& pg = previous.general;
    if (has(1)) g.enabled = pg.enabled;
    if (has(2)) g.enableInThirdPerson = pg.enableInThirdPerson;
    if (has(3)) g.contextTransitionSmoothing = pg.contextTransitionSmoothing;
    if (has(4)) g.turningRollAccumulation = pg.turningRollAccumulation;
    if (has(5)) g.turningRollIntensity = pg.turningRollIntensity;
    if (has(6)) g.turningRollSmoothing = pg.turningRollSmoothing;
    if (has(7)) g.cameraSwayIntensity = pg.cameraSwayIntensity;
    if (has(8)) g.cameraSwayFrequency = pg.cameraSwayFrequency;
    if (has(9)) g.cameraSwayFadeInDelay = pg.cameraSwayFadeInDelay;
    if (has(10)) g.cameraSwayFadeInLength = pg.cameraSwayFadeInLength;
    if (has(11)) g.cameraSwayFadeOutLength = pg.cameraSwayFadeOutLength;
    if (has(12)) g.screenShakesMaxIntensity = pg.screenShakesMaxIntensity;
    if (has(13)) g.screenShakesMaxFrequency = pg.screenShakesMaxFrequency;
    if (has(14)) g.explosionTrauma = pg.explosionTrauma;
    if (has(15)) g.thunderTrauma = pg.thunderTrauma;
    if (has(16)) g.handSwingTrauma = pg.handSwingTrauma;

    auto restoreContextual = [&](ConfigData::Contextual& c, ConfigData::Contextual const& p, int base) noexcept {
        if (has(base + 0)) c.strafingRollFactor = p.strafingRollFactor;
        if (has(base + 1)) c.forwardVelocityPitchFactor = p.forwardVelocityPitchFactor;
        if (has(base + 2)) c.verticalVelocityPitchFactor = p.verticalVelocityPitchFactor;
        if (has(base + 3)) c.horizontalVelocitySmoothingFactor = p.horizontalVelocitySmoothingFactor;
        if (has(base + 4)) c.verticalVelocitySmoothingFactor = p.verticalVelocitySmoothingFactor;
        if (has(base + 5)) c.cameraSmoothing = p.cameraSmoothing;
    };
    restoreContextual(dst.walking, previous.walking, 17);
    restoreContextual(dst.sprinting, previous.sprinting, 23);
    restoreContextual(dst.swimming, previous.swimming, 29);
    restoreContextual(dst.flying, previous.flying, 35);
    restoreContextual(dst.mounts, previous.mounts, 41);
    restoreContextual(dst.vehicles, previous.vehicles, 47);

    if (has(53)) {
        try {
            dst.client.openMenuKey = previous.client.openMenuKey;
        } catch (...) {
        }
    }
    if (has(54)) dst.client.autoReloadConfig = previous.client.autoReloadConfig;
}

std::string serializeConfigToml(ConfigData const& current) noexcept {
    try {
        ConfigData const def{};
        std::ostringstream out;
        out.imbue(std::locale::classic());

        writeFieldInt(out, 0, "Metadata, do not modify.", def.configVersion, "configVersion", ConfigData::CONFIG_VERSION);

        out << "\r\n[general]\r\n\r\n";
        writeFieldBool(out, 1, "Toggles all of the mod's features.", def.general.enabled, "enabled", current.general.enabled);
        writeFieldBool(out, 1, "Disable this to make the mod's effects exclusive to first-person view.",
            def.general.enableInThirdPerson, "enableInThirdPerson", current.general.enableInThirdPerson);
        writeFieldDouble(out, 1,
            "How smooth should transitions between contextual profiles such as walking and swimming be.",
            def.general.contextTransitionSmoothing, "contextTransitionSmoothing", current.general.contextTransitionSmoothing);
        writeFieldDouble(out, 1,
            "Sensitivity of the camera roll rotation caused by turning around horizontally.",
            def.general.turningRollAccumulation, "turningRollAccumulation", current.general.turningRollAccumulation);
        writeFieldDouble(out, 1,
            "Maximum strength of the camera roll rotation caused by turning around horizontally.",
            def.general.turningRollIntensity, "turningRollIntensity", current.general.turningRollIntensity);
        writeFieldDouble(out, 1,
            "Smoothness of the decay of the camera roll rotation caused by turning around horizontally.",
            def.general.turningRollSmoothing, "turningRollSmoothing", current.general.turningRollSmoothing);
        writeFieldDouble(out, 1,
            "Strength of smooth random sway that kicks in when the player idles for enough time.",
            def.general.cameraSwayIntensity, "cameraSwayIntensity", current.general.cameraSwayIntensity);
        writeFieldDouble(out, 1,
            "Frequency of smooth random sway that kicks in when the player idles for enough time.",
            def.general.cameraSwayFrequency, "cameraSwayFrequency", current.general.cameraSwayFrequency);
        writeFieldDouble(out, 1,
            "Amount of time that the player must idle for before smooth random sway starts to fade-in.",
            def.general.cameraSwayFadeInDelay, "cameraSwayFadeInDelay", current.general.cameraSwayFadeInDelay);
        writeFieldDouble(out, 1,
            "Amount of time it takes for smooth random sway to fade-in after the player idles for enough time.",
            def.general.cameraSwayFadeInLength, "cameraSwayFadeInLength", current.general.cameraSwayFadeInLength);
        writeFieldDouble(out, 1,
            "Amount of time it takes for smooth random sway to fade-out when the player starts moving after idling.",
            def.general.cameraSwayFadeOutLength, "cameraSwayFadeOutLength", current.general.cameraSwayFadeOutLength);
        writeFieldDouble(out, 1,
            "Maximum strength of all screen shaking effects.",
            def.general.screenShakesMaxIntensity, "screenShakesMaxIntensity", current.general.screenShakesMaxIntensity);
        writeFieldDouble(out, 1,
            "Speed at which screen shaking rotations change direction or oscillate.",
            def.general.screenShakesMaxFrequency, "screenShakesMaxFrequency", current.general.screenShakesMaxFrequency);
        writeFieldDouble(out, 1,
            "A [0..1] value linked to the strength of screen shaking caused by explosions.",
            def.general.explosionTrauma, "explosionTrauma", current.general.explosionTrauma);
        writeFieldDouble(out, 1,
            "A [0..1] value linked to the strength of screen shaking caused by lightning bolt-tied thunder.",
            def.general.thunderTrauma, "thunderTrauma", current.general.thunderTrauma);
        writeFieldDouble(out, 1,
            "A [0..1] value linked to the strength of screen shaking caused by any actions that swing the player's arm. Best kept very low.",
            def.general.handSwingTrauma, "handSwingTrauma", current.general.handSwingTrauma);

        writeContextualSection(out, "walking",   current.walking,   def.walking);
        writeContextualSection(out, "sprinting", current.sprinting, def.sprinting);
        writeContextualSection(out, "swimming",  current.swimming,  def.swimming);
        writeContextualSection(out, "flying",    current.flying,    def.flying);
        writeContextualSection(out, "mounts",    current.mounts,    def.mounts);
        writeContextualSection(out, "vehicles",  current.vehicles,  def.vehicles);

        out << "\r\n[client]\r\n\r\n";
        writeFieldString(out, 1,
            "Optional hotkey to open the in-game settings panel (\"none\" for command-only via /co or /cameraoverhaul, or e.g. \"F9\").",
            def.client.openMenuKey, "openMenuKey", current.client.openMenuKey);
        writeFieldBool(out, 1,
            "Automatically hot-reload cameraoverhaul.toml when edited on disk.",
            def.client.autoReloadConfig, "autoReloadConfig", current.client.autoReloadConfig);

        return out.str();
    } catch (...) {
        return {};
    }
}

} // namespace co
