// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace co {

// Converts a human-readable key name ("none", "F1".."F24", "A".."Z", "0".."9",
// "INSERT", "DELETE", "HOME", "END", "PAGEUP", "PAGEDOWN") to a Win32 VK code.
// Returns 0 for "none", or -1 for invalid names.
inline int keyCodeFromName(std::string_view raw) noexcept {
    while (!raw.empty() && (raw.front() == ' ' || raw.front() == '\t' || raw.front() == '"')) raw.remove_prefix(1);
    while (!raw.empty() && (raw.back() == ' ' || raw.back() == '\t' || raw.back() == '"')) raw.remove_suffix(1);
    if (raw.empty()) return 0;

    std::string up;
    up.reserve(raw.size());
    for (char c : raw) {
        up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }

    if (up == "NONE" || up == "OFF" || up == "UNBOUND") return 0;
    if (up == "INSERT" || up == "INS") return 0x2D;
    if (up == "DELETE" || up == "DEL") return 0x2E;
    if (up == "HOME") return 0x24;
    if (up == "END") return 0x23;
    if (up == "PAGEUP" || up == "PGUP") return 0x21;
    if (up == "PAGEDOWN" || up == "PGDN") return 0x22;

    if (up.size() == 1) {
        char const c = up[0];
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return static_cast<int>(c);
        return -1;
    }

    if (up.size() >= 2 && up.size() <= 3 && up[0] == 'F') {
        if (up[1] == '0') return -1;
        int n = 0;
        for (size_t i = 1; i < up.size(); ++i) {
            if (up[i] < '0' || up[i] > '9') return -1;
            n = n * 10 + (up[i] - '0');
        }
        if (n >= 1 && n <= 24) return 0x6F + n; // VK_F1 = 0x70 = 112
    }

    return -1;
}

inline std::string keyNameFromCode(int vk) {
    if (vk <= 0) return "none";
    if (vk >= 0x70 && vk <= 0x87) return "F" + std::to_string(vk - 0x6F);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    switch (vk) {
    case 0x2D: return "Insert";
    case 0x2E: return "Delete";
    case 0x24: return "Home";
    case 0x23: return "End";
    case 0x21: return "PageUp";
    case 0x22: return "PageDown";
    default:   return "none";
    }
}

inline bool isBindableMenuKey(int vk) noexcept {
    if (vk <= 0) return false;
    if (vk == 0x1B) return false; // Escape reserved for closing UI
    if (vk >= 0x70 && vk <= 0x87) return true; // F1..F24
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return true;
    return vk == 0x2D || vk == 0x2E || vk == 0x24 || vk == 0x23 || vk == 0x21 || vk == 0x22;
}

enum class CommandKind {
    NotOurs = 0,
    OpenUi,
    SetEnabled,
    ToggleEnabled,
    ReloadConfig,
    PresetUpstream,
    PresetPvp,
    SetOpenKey,
    Help,
    InvalidUsage,
};

struct ParsedCommand {
    CommandKind kind       = CommandKind::NotOurs;
    bool        boolArg    = false;
    int         keyCodeArg = 0;
    std::string keyNameArg{};
    std::string errorMsg{};
};

inline ParsedCommand parseClientCommand(std::string_view raw) {
    ParsedCommand out{};
    while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.front()))) raw.remove_prefix(1);
    while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back()))) raw.remove_suffix(1);
    if (raw.empty()) return out;

    char const prefix = raw.front();
    if (prefix != '/' && prefix != '.') return out;
    raw.remove_prefix(1);

    std::vector<std::string> tokens;
    size_t i = 0;
    while (i < raw.size()) {
        while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
        if (i >= raw.size()) break;
        size_t const start = i;
        while (i < raw.size() && !std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
        tokens.emplace_back(raw.substr(start, i - start));
    }
    if (tokens.empty()) return out;

    auto toLower = [](std::string_view s) {
        std::string r;
        r.reserve(s.size());
        for (char c : s) r.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        return r;
    };

    std::string const root = toLower(tokens[0]);
    if (root != "cameraoverhaul" && root != "co") return out;

    if (tokens.size() == 1) {
        out.kind = CommandKind::OpenUi;
        return out;
    }

    std::string const sub = toLower(tokens[1]);
    if (sub == "ui" || sub == "menu" || sub == "config" || sub == "settings") {
        out.kind = CommandKind::OpenUi;
        return out;
    }
    if (sub == "on" || sub == "enable") {
        out.kind    = CommandKind::SetEnabled;
        out.boolArg = true;
        return out;
    }
    if (sub == "off" || sub == "disable") {
        out.kind    = CommandKind::SetEnabled;
        out.boolArg = false;
        return out;
    }
    if (sub == "toggle") {
        out.kind = CommandKind::ToggleEnabled;
        return out;
    }
    if (sub == "reload") {
        out.kind = CommandKind::ReloadConfig;
        return out;
    }
    if (sub == "help" || sub == "?") {
        out.kind = CommandKind::Help;
        return out;
    }
    if (sub == "preset") {
        if (tokens.size() < 3) {
            out.kind     = CommandKind::InvalidUsage;
            out.errorMsg = "Usage: /co preset <default|pvp>";
            return out;
        }
        std::string const p = toLower(tokens[2]);
        if (p == "default" || p == "upstream") {
            out.kind = CommandKind::PresetUpstream;
            return out;
        }
        if (p == "pvp" || p == "nosmooth" || p == "nosmoothing") {
            out.kind = CommandKind::PresetPvp;
            return out;
        }
        out.kind     = CommandKind::InvalidUsage;
        out.errorMsg = "Unknown preset. Use: default or pvp";
        return out;
    }
    if (sub == "key" || sub == "bind") {
        if (tokens.size() < 3) {
            out.kind     = CommandKind::InvalidUsage;
            out.errorMsg = "Usage: /co key <F1-F24|A-Z|none>";
            return out;
        }
        int const vk = keyCodeFromName(tokens[2]);
        if (vk < 0) {
            out.kind     = CommandKind::InvalidUsage;
            out.errorMsg = "Invalid key. Use F1-F24, A-Z, 0-9, Insert/Home/End, or none";
            return out;
        }
        out.kind       = CommandKind::SetOpenKey;
        out.keyCodeArg = vk;
        out.keyNameArg = keyNameFromCode(vk);
        return out;
    }

    out.kind     = CommandKind::InvalidUsage;
    out.errorMsg = "Unknown subcommand. Try /co help";
    return out;
}

} // namespace co
