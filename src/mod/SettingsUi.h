// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <ll/api/event/Listener.h>
#include <ll/api/mod/NativeMod.h>

#include "core/ConfigData.hpp"

class ClientInstance;
class MinecraftUIRenderContext;
namespace ll::event {
inline namespace input {
class KeyInputEvent;
class MouseInputEvent;
} // namespace input
inline namespace render {
class AfterUIRenderEvent;
} // namespace render
} // namespace ll::event

namespace comod {

// Interactive mouse-driven in-game settings panel rendered over hud_screen.
// Opened via /cameraoverhaul (/co) command or an optional user-configured hotkey (default: none).
class SettingsUi {
public:
    struct Callbacks {
        std::function<co::ConfigData()>                    getConfig;
        std::function<void(co::ConfigData const&, bool)>   setConfigAndSave; // (cfg, resetIntegrators)
        std::function<bool()>                              reloadFromDisk;
        std::function<int()>                               getOpenKeyCode;
    };

    SettingsUi() = default;

    bool enable(std::shared_ptr<ll::mod::NativeMod> const& self, Callbacks callbacks);
    void disable();

    // Requests the panel to open as soon as gameplay hud_screen is active (e.g. right after closing chat).
    void requestOpen() noexcept;
    void requestClose(bool regrabMouse) noexcept;
    bool isOpen() const noexcept { return mActive.load(std::memory_order_relaxed); }

private:
    using Clock = std::chrono::steady_clock;

    enum class Tab : int { General = 0, Profiles = 1 };

    struct Rect {
        float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
        float w() const noexcept { return x1 - x0; }
        float h() const noexcept { return y1 - y0; }
        bool  contains(float x, float y) const noexcept { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
    };

    void onKey(ll::event::KeyInputEvent& ev) noexcept;
    void onMouse(ll::event::MouseInputEvent& ev) noexcept;
    void onRender(ll::event::render::AfterUIRenderEvent& ev) noexcept;

    void openNow(ClientInstance& client) noexcept;
    void finishClose(ClientInstance* client, bool regrabMouse) noexcept;
    void keepCursorVisible(ClientInstance& client, Clock::time_point now) noexcept;
    void setStatus(std::string msg, bool warn = false) noexcept;

    void handleKeys(co::ConfigData& cfg, bool& changed, bool& resetIntegrators);
    void handleClick(
        float           mx,
        float           my,
        bool            shift,
        Rect const&     panel,
        co::ConfigData& cfg,
        bool&           changed,
        bool&           resetIntegrators
    );
    void drawPanel(
        MinecraftUIRenderContext& ctx,
        float                     ox,
        float                     oy,
        Rect const&               panel,
        float                     mx,
        float                     my,
        co::ConfigData const&     cfg
    );

    static co::ConfigData::Contextual&       contextualByIndex(co::ConfigData& cfg, int idx) noexcept;
    static co::ConfigData::Contextual const& contextualByIndex(co::ConfigData const& cfg, int idx) noexcept;

    Callbacks               mCb{};
    ll::event::ListenerPtr  mKeyListener{};
    ll::event::ListenerPtr  mMouseListener{};
    ll::event::ListenerPtr  mRenderListener{};
    bool                    mGrabHookInstalled = false;

    std::atomic<bool>    mActive{false};
    std::atomic<bool>    mClosePending{false};
    std::atomic<bool>    mRegrabOnClose{false};
    std::atomic<bool>    mToggleKeyHeld{false};
    std::atomic<bool>    mCapturingKey{false};
    std::atomic<int64_t> mOpenRequestedAt{0};
    std::atomic<int64_t> mLastFrameAt{0};

    std::mutex       mKeyMutex{};
    std::vector<int> mKeyQueue{};

    Tab               mTab            = Tab::General;
    int               mProfileIdx     = 0; // 0=Walk, 1=Sprint, 2=Swim, 3=Fly, 4=Mount, 5=Vehicle
    bool              mPrevLeftDown   = true;
    Clock::time_point mLastRelease{};
    std::string       mStatusText{};
    bool              mStatusWarn     = false;
    Clock::time_point mStatusUntil{};
};

} // namespace comod
