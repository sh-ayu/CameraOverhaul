// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include "SettingsUi.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <ll/api/event/EventBus.h>
#include <ll/api/event/input/KeyInputEvent.h>
#include <ll/api/event/input/MouseInputEvent.h>
#include <ll/api/event/render/UIRenderEvent.h>
#include <ll/api/memory/Hook.h>
#include <ll/api/service/TargetedBedrock.h>

#include <mc/client/game/ClientInstance.h>
#include <mc/client/game/IMinecraftGame.h>
#include <mc/client/gui/CaretMeasureData.h>
#include <mc/client/gui/TextAlignment.h>
#include <mc/client/gui/TextMeasureData.h>
#include <mc/client/gui/screens/ScreenView.h>
#include <mc/client/renderer/screen/MinecraftUIRenderContext.h>
#include <mc/deps/core/math/Color.h>
#include <mc/deps/input/MouseAction.h>
#include <mc/deps/input/RectangleArea.h>

#include "core/CommandParser.hpp"

#ifndef CO_MOD_VERSION
#define CO_MOD_VERSION "2.0.6"
#endif

namespace comod {
namespace {

using Clock = std::chrono::steady_clock;

constexpr auto kHeartbeatTimeout    = std::chrono::milliseconds(300);
constexpr auto kOpenRequestLifetime = std::chrono::milliseconds(3500); // Allows chat screen to close after /co
constexpr auto kReleaseRetry        = std::chrono::milliseconds(250);
constexpr auto kStatusLifetime      = std::chrono::milliseconds(3000);

constexpr float kPanelW       = 292.f;
constexpr float kPad          = 8.f;
constexpr float kTitleH       = 20.f;
constexpr float kTabH         = 15.f;
constexpr float kRowH         = 16.f;
constexpr float kBtnH         = 15.f;
constexpr float kGap          = 4.f;
constexpr float kFooterH      = 60.f;

constexpr char const* kProfileNames[6] = {"Walk", "Sprint", "Swim", "Fly", "Mount", "Vehicle"};

// Palette
const ::mce::Color kBgColor(0.07f, 0.08f, 0.11f, 1.0f);
const ::mce::Color kCardColor(0.11f, 0.13f, 0.17f, 1.0f);
const ::mce::Color kBtnColor(0.16f, 0.19f, 0.25f, 1.0f);
const ::mce::Color kBtnHover(0.24f, 0.30f, 0.40f, 1.0f);
const ::mce::Color kAccent(0.22f, 0.56f, 0.90f, 1.0f);
const ::mce::Color kAccentHover(0.30f, 0.65f, 0.96f, 1.0f);
const ::mce::Color kGreen(0.18f, 0.62f, 0.36f, 1.0f);
const ::mce::Color kRed(0.68f, 0.24f, 0.24f, 1.0f);
const ::mce::Color kBorder(0.35f, 0.42f, 0.54f, 1.0f);
const ::mce::Color kTextMain(0.95f, 0.97f, 1.00f, 1.0f);
const ::mce::Color kTextMuted(0.70f, 0.76f, 0.84f, 1.0f);
const ::mce::Color kTextWarn(1.00f, 0.78f, 0.32f, 1.0f);

std::atomic<int64_t> gGrabBlockedUntil{0};

int64_t toStamp(Clock::time_point t) noexcept { return t.time_since_epoch().count(); }
Clock::time_point fromStamp(int64_t v) noexcept { return Clock::time_point(Clock::duration(v)); }

LL_TYPE_INSTANCE_HOOK(
    CoUiGrabMouseHook,
    ll::memory::HookPriority::Normal,
    ClientInstance,
    &ClientInstance::$grabMouse,
    void
) {
    if (toStamp(Clock::now()) < gGrabBlockedUntil.load(std::memory_order_relaxed)) {
        return;
    }
    origin();
}

::RectangleArea makeArea(float x0, float y0, float x1, float y1, float ox, float oy) noexcept {
    ::RectangleArea a{};
    a._x0 = x0 + ox;
    a._y0 = y0 + oy;
    a._x1 = x1 + ox;
    a._y1 = y1 + oy;
    return a;
}

void drawFill(MinecraftUIRenderContext& ctx, float x0, float y0, float x1, float y1, float ox, float oy, ::mce::Color const& c, float alpha) {
    ctx.fillRectangle(makeArea(x0, y0, x1, y1, ox, oy), c, alpha);
}

void drawOutline(MinecraftUIRenderContext& ctx, float x0, float y0, float x1, float y1, float ox, float oy, ::mce::Color const& c, float alpha) {
    ctx.drawRectangle(makeArea(x0, y0, x1, y1, ox, oy), c, alpha, 1);
}

void drawText(
    MinecraftUIRenderContext& ctx,
    float                     x,
    float                     y,
    float                     w,
    float                     h,
    float                     ox,
    float                     oy,
    std::string               str,
    ::mce::Color const&       color,
    ::ui::TextAlignment       align = ::ui::TextAlignment::Left,
    float                     scale = 0.85f
) {
    ::TextMeasureData data{scale, 0.0f, true, false, false, align};
    ::CaretMeasureData caret{0, false};
    ctx.drawDebugText(makeArea(x, y, x + w, y + h, ox, oy), std::move(str), color, 1.0f, align, data, caret);
}

std::string fmtNum(double v) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "%.2f", v);
    return buf;
}

double round2(double v) noexcept {
    return std::round(v * 100.0) / 100.0;
}

} // namespace

co::ConfigData::Contextual& SettingsUi::contextualByIndex(co::ConfigData& cfg, int idx) noexcept {
    switch (idx) {
    case 1:  return cfg.sprinting;
    case 2:  return cfg.swimming;
    case 3:  return cfg.flying;
    case 4:  return cfg.mounts;
    case 5:  return cfg.vehicles;
    default: return cfg.walking;
    }
}

co::ConfigData::Contextual const& SettingsUi::contextualByIndex(co::ConfigData const& cfg, int idx) noexcept {
    switch (idx) {
    case 1:  return cfg.sprinting;
    case 2:  return cfg.swimming;
    case 3:  return cfg.flying;
    case 4:  return cfg.mounts;
    case 5:  return cfg.vehicles;
    default: return cfg.walking;
    }
}

bool SettingsUi::enable(std::shared_ptr<ll::mod::NativeMod> const& self, Callbacks callbacks) {
    mCb = std::move(callbacks);
    auto& bus = ll::event::EventBus::getInstance();

    if (!mKeyListener) {
        mKeyListener = bus.emplaceListener<ll::event::KeyInputEvent>(
            [this](ll::event::KeyInputEvent& ev) { onKey(ev); },
            ll::event::EventPriority::High,
            self
        );
    }
    if (!mMouseListener) {
        mMouseListener = bus.emplaceListener<ll::event::MouseInputEvent>(
            [this](ll::event::MouseInputEvent& ev) { onMouse(ev); },
            ll::event::EventPriority::High,
            self
        );
    }
    if (!mRenderListener) {
        mRenderListener = bus.emplaceListener<ll::event::render::AfterUIRenderEvent>(
            [this](ll::event::render::AfterUIRenderEvent& ev) { onRender(ev); },
            ll::event::EventPriority::Low,
            self
        );
    }
    if (!mGrabHookInstalled) {
        mGrabHookInstalled = (CoUiGrabMouseHook::hook() == 0);
    }
    return mKeyListener && mMouseListener && mRenderListener;
}

void SettingsUi::disable() {
    mActive.store(false, std::memory_order_relaxed);
    mClosePending.store(false, std::memory_order_relaxed);
    mOpenRequestedAt.store(0, std::memory_order_relaxed);
    mToggleKeyHeld.store(false, std::memory_order_relaxed);
    mCapturingKey.store(false, std::memory_order_relaxed);
    gGrabBlockedUntil.store(0, std::memory_order_relaxed);

    if (mGrabHookInstalled) {
        try { CoUiGrabMouseHook::unhook(); } catch (...) {}
        mGrabHookInstalled = false;
    }

    auto& bus = ll::event::EventBus::getInstance();
    for (auto* listener : {&mKeyListener, &mMouseListener, &mRenderListener}) {
        if (*listener) {
            try { bus.removeListener(*listener); } catch (...) {}
            listener->reset();
        }
    }

    std::lock_guard<std::mutex> lock(mKeyMutex);
    mKeyQueue.clear();
}

void SettingsUi::requestOpen() noexcept {
    mOpenRequestedAt.store(toStamp(Clock::now()), std::memory_order_relaxed);
}

void SettingsUi::requestClose(bool regrabMouse) noexcept {
    mActive.store(false, std::memory_order_relaxed);
    mCapturingKey.store(false, std::memory_order_relaxed);
    gGrabBlockedUntil.store(0, std::memory_order_relaxed);
    mRegrabOnClose.store(regrabMouse, std::memory_order_relaxed);
    mClosePending.store(true, std::memory_order_relaxed);
}

void SettingsUi::setStatus(std::string msg, bool warn) noexcept {
    mStatusText  = std::move(msg);
    mStatusWarn  = warn;
    mStatusUntil = Clock::now() + kStatusLifetime;
}

void SettingsUi::onKey(ll::event::KeyInputEvent& ev) noexcept {
    try {
        int const  code    = ev.keyCode();
        bool const down    = ev.isDown();
        int const  openKey = mCb.getOpenKeyCode ? mCb.getOpenKeyCode() : 0;

        if (openKey > 0 && code == openKey && !down) {
            mToggleKeyHeld.store(false, std::memory_order_relaxed);
        }

        if (mActive.load(std::memory_order_relaxed)) {
            auto const now = Clock::now();
            if (now - fromStamp(mLastFrameAt.load(std::memory_order_relaxed)) > kHeartbeatTimeout) {
                requestClose(false);
                return;
            }
            if (!down) return;
            ev.cancel();

            if (mCapturingKey.load(std::memory_order_relaxed)) {
                std::lock_guard<std::mutex> lock(mKeyMutex);
                if (mKeyQueue.size() < 16) mKeyQueue.push_back(code);
                return;
            }
            if (code == VK_ESCAPE || (openKey > 0 && code == openKey && !mToggleKeyHeld.exchange(true))) {
                requestClose(true);
                return;
            }
            return;
        }

        if (openKey > 0 && down && code == openKey && !mToggleKeyHeld.exchange(true)) {
            requestOpen();
        }
    } catch (...) {
    }
}

void SettingsUi::onMouse(ll::event::MouseInputEvent& ev) noexcept {
    try {
        if (!mActive.load(std::memory_order_relaxed)) return;
        auto const now = Clock::now();
        if (now - fromStamp(mLastFrameAt.load(std::memory_order_relaxed)) > kHeartbeatTimeout) {
            requestClose(false);
            return;
        }
        char const btn = ev.actionButtonId();
        bool const isBtn = btn == ::MouseAction::ActionLeft || btn == ::MouseAction::ActionRight ||
                           btn == ::MouseAction::ActionMiddle || btn == ::MouseAction::ActionX1 ||
                           btn == ::MouseAction::ActionX2;
        if (isBtn && ev.buttonData() == ::MouseAction::DataUp) return;
        ev.cancel();
    } catch (...) {
    }
}

void SettingsUi::openNow(ClientInstance& client) noexcept {
    auto const now = Clock::now();
    mLastFrameAt.store(toStamp(now), std::memory_order_relaxed);
    mCapturingKey.store(false, std::memory_order_relaxed);
    mPrevLeftDown = true;
    {
        std::lock_guard<std::mutex> lock(mKeyMutex);
        mKeyQueue.clear();
    }
    mActive.store(true, std::memory_order_relaxed);
    gGrabBlockedUntil.store(toStamp(now + kHeartbeatTimeout), std::memory_order_relaxed);
    mLastRelease = now;
    try {
        client.releaseMouse();
    } catch (...) {
    }
}

void SettingsUi::finishClose(ClientInstance* client, bool regrabMouse) noexcept {
    mCapturingKey.store(false, std::memory_order_relaxed);
    gGrabBlockedUntil.store(0, std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(mKeyMutex);
        mKeyQueue.clear();
    }
    if (regrabMouse && client) {
        try {
            client->grabMouse();
        } catch (...) {
        }
    }
}

void SettingsUi::keepCursorVisible(ClientInstance& client, Clock::time_point now) noexcept {
    CURSORINFO info{};
    info.cbSize = sizeof(info);
    bool const hidden = GetCursorInfo(&info) && !(info.flags & CURSOR_SHOWING);
    bool       grabbed = false;
    try {
        grabbed = client.getMouseGrabbed();
    } catch (...) {
    }
    if (!grabbed && !hidden) return;
    if (now - mLastRelease < kReleaseRetry) return;
    mLastRelease = now;
    try {
        client.releaseMouse();
    } catch (...) {
    }
}

void SettingsUi::handleKeys(co::ConfigData& cfg, bool& changed, bool& /*resetIntegrators*/) {
    std::vector<int> pending;
    {
        std::lock_guard<std::mutex> lock(mKeyMutex);
        pending.swap(mKeyQueue);
    }
    for (int code : pending) {
        if (mCapturingKey.load(std::memory_order_relaxed)) {
            mCapturingKey.store(false, std::memory_order_relaxed);
            if (code == VK_ESCAPE) {
                setStatus("Keybind unchanged");
            } else if (code == VK_BACK || code == VK_DELETE) {
                cfg.client.openMenuKey = "none";
                changed                = true;
                setStatus("Menu key unbound (use /co)");
            } else if (co::isBindableMenuKey(code)) {
                cfg.client.openMenuKey = co::keyNameFromCode(code);
                changed                = true;
                setStatus("Menu key bound to " + cfg.client.openMenuKey);
            } else {
                setStatus("Use F1-F24, A-Z, 0-9, or Backspace to unbind", true);
            }
        }
    }
}

void SettingsUi::onRender(ll::event::render::AfterUIRenderEvent& ev) noexcept {
    try {
        auto ref = ll::service::getClientInstance();
        ClientInstance* client = ref.has_value() ? &ref.value() : nullptr;

        bool menu    = false;
        bool inWorld = false;
        if (client) {
            menu    = client->isShowingMenu() || client->isShowingPauseScreen();
            inWorld = client->getLocalPlayer() != nullptr && client->getMinecraftGame().isInGame();
        }

        if (mActive.load(std::memory_order_relaxed) && (!client || menu || !inWorld)) {
            requestClose(false);
        }
        if (mClosePending.exchange(false, std::memory_order_relaxed)) {
            finishClose(client, mRegrabOnClose.load(std::memory_order_relaxed) && client && !menu && inWorld);
        }

        if (ev.screenView().getScreenName() != "hud_screen") return;
        if (!client || menu || !inWorld) return;

        auto const now = Clock::now();
        if (!mActive.load(std::memory_order_relaxed)) {
            int64_t const req = mOpenRequestedAt.load(std::memory_order_relaxed);
            if (req == 0) return;
            if (now - fromStamp(req) > kOpenRequestLifetime) {
                mOpenRequestedAt.store(0, std::memory_order_relaxed);
                return;
            }
            mOpenRequestedAt.store(0, std::memory_order_relaxed);
            openNow(*client);
        }

        mLastFrameAt.store(toStamp(now), std::memory_order_relaxed);
        gGrabBlockedUntil.store(toStamp(now + kHeartbeatTimeout), std::memory_order_relaxed);

        auto& ctx  = ev.uiRenderContext();
        auto  clip = ctx.getFullClippingRectangle();
        float const ox = clip._x0;
        float const oy = clip._y0;
        float const sw = clip._x1 - clip._x0;
        float const sh = clip._y1 - clip._y0;
        if (!(sw > 0.f && sh > 0.f)) return;

        float mx = -1000.f, my = -1000.f;
        bool  leftNow = false;
        bool  shift   = false;
        HWND  wnd     = GetForegroundWindow();
        DWORD pid     = 0;
        if (wnd) GetWindowThreadProcessId(wnd, &pid);
        if (wnd && pid == GetCurrentProcessId()) {
            keepCursorVisible(*client, now);
            POINT cur{};
            RECT  rc{};
            if (GetCursorPos(&cur) && ScreenToClient(wnd, &cur) && GetClientRect(wnd, &rc) &&
                rc.right > 0 && rc.bottom > 0) {
                mx = static_cast<float>(cur.x) * sw / static_cast<float>(rc.right);
                my = static_cast<float>(cur.y) * sh / static_cast<float>(rc.bottom);
                bool const swap = GetSystemMetrics(SM_SWAPBUTTON) != 0;
                leftNow         = (GetAsyncKeyState(swap ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0;
                shift           = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
            }
        }

        // Compute centered panel geometry.
        int const   rowCount = (mTab == Tab::General) ? 8 : 7; // Profiles tab has 1 profile-selector row + 6 value rows
        float const panelH   = kTitleH + kTabH + 6.f + static_cast<float>(rowCount) * kRowH + 8.f + kFooterH;
        Rect const  panel{
            std::floor((sw - kPanelW) * 0.5f),
            std::floor((sh - panelH) * 0.5f),
            std::floor((sw - kPanelW) * 0.5f) + kPanelW,
            std::floor((sh - panelH) * 0.5f) + panelH,
        };

        co::ConfigData cfg = mCb.getConfig ? mCb.getConfig() : co::ConfigData{};
        bool           changed          = false;
        bool           resetIntegrators = false;

        handleKeys(cfg, changed, resetIntegrators);

        bool const clicked = leftNow && !mPrevLeftDown;
        mPrevLeftDown      = leftNow;
        if (clicked && mActive.load(std::memory_order_relaxed)) {
            handleClick(mx, my, shift, panel, cfg, changed, resetIntegrators);
        }

        if (changed && mCb.setConfigAndSave) {
            mCb.setConfigAndSave(cfg, resetIntegrators);
        }

        if (mActive.load(std::memory_order_relaxed)) {
            drawPanel(ctx, ox, oy, panel, mx, my, cfg);
        }
    } catch (...) {
    }
}

void SettingsUi::handleClick(
    float           mx,
    float           my,
    bool            shift,
    Rect const&     panel,
    co::ConfigData& cfg,
    bool&           changed,
    bool&           resetIntegrators
) {
    float const mult = shift ? 5.0f : 1.0f;

    // Close [X] top-right
    Rect const closeX{panel.x1 - 18.f, panel.y0 + 3.f, panel.x1 - 4.f, panel.y0 + 17.f};
    if (closeX.contains(mx, my)) {
        requestClose(true);
        return;
    }

    // Tabs row
    float const tabY = panel.y0 + kTitleH;
    float const tabW = (kPanelW - 2.f * kPad - kGap) * 0.5f;
    Rect const  tabGen{panel.x0 + kPad, tabY, panel.x0 + kPad + tabW, tabY + kTabH};
    Rect const  tabPro{tabGen.x1 + kGap, tabY, panel.x1 - kPad, tabY + kTabH};
    if (tabGen.contains(mx, my)) { mTab = Tab::General; return; }
    if (tabPro.contains(mx, my)) { mTab = Tab::Profiles; return; }

    float const rowsTop = tabY + kTabH + 6.f;
    float const minusX  = panel.x1 - kPad - 76.f;
    float const plusX   = panel.x1 - kPad - 18.f;
    float const toggleX = panel.x1 - kPad - 54.f;

    auto hitMinus = [&](int row) {
        float const y = rowsTop + static_cast<float>(row) * kRowH + 1.f;
        return Rect{minusX, y, minusX + 18.f, y + kRowH - 2.f}.contains(mx, my);
    };
    auto hitPlus = [&](int row) {
        float const y = rowsTop + static_cast<float>(row) * kRowH + 1.f;
        return Rect{plusX, y, plusX + 18.f, y + kRowH - 2.f}.contains(mx, my);
    };
    auto hitToggle = [&](int row) {
        float const y = rowsTop + static_cast<float>(row) * kRowH + 1.f;
        return Rect{toggleX, y, panel.x1 - kPad, y + kRowH - 2.f}.contains(mx, my);
    };
    auto adjust = [&](int row, double& target, double step, double minV, double maxV) {
        if (hitMinus(row)) {
            target  = std::clamp(round2(target - step * mult), minV, maxV);
            changed = true;
            return true;
        }
        if (hitPlus(row)) {
            target  = std::clamp(round2(target + step * mult), minV, maxV);
            changed = true;
            return true;
        }
        return false;
    };

    if (mTab == Tab::General) {
        if (hitToggle(0)) { cfg.general.enabled = !cfg.general.enabled; changed = true; resetIntegrators = true; return; }
        if (hitToggle(1)) { cfg.general.enableInThirdPerson = !cfg.general.enableInThirdPerson; changed = true; return; }
        if (adjust(2, cfg.general.turningRollIntensity, 0.1, -10.0, 10.0)) return;
        if (adjust(3, cfg.general.turningRollAccumulation, 0.1, 0.0, 10.0)) return;
        if (adjust(4, cfg.general.cameraSwayIntensity, 0.1, 0.0, 5.0)) return;
        if (adjust(5, cfg.general.screenShakesMaxIntensity, 0.25, 0.0, 10.0)) return;
        if (adjust(6, cfg.general.explosionTrauma, 0.1, 0.0, 1.0)) return;
        if (adjust(7, cfg.general.handSwingTrauma, 0.01, 0.0, 1.0)) return;
    } else {
        // Row 0: 6 profile selector pills
        float const pillW = (kPanelW - 2.f * kPad - 5.f * 2.f) / 6.f;
        float const py    = rowsTop + 1.f;
        for (int i = 0; i < 6; ++i) {
            float const px = panel.x0 + kPad + static_cast<float>(i) * (pillW + 2.f);
            if (Rect{px, py, px + pillW, py + kRowH - 2.f}.contains(mx, my)) {
                mProfileIdx = i;
                return;
            }
        }
        auto& ctxCfg = contextualByIndex(cfg, mProfileIdx);
        if (adjust(1, ctxCfg.strafingRollFactor, 1.0, -60.0, 60.0)) return;
        if (adjust(2, ctxCfg.forwardVelocityPitchFactor, 1.0, -60.0, 60.0)) return;
        if (adjust(3, ctxCfg.verticalVelocityPitchFactor, 0.5, -30.0, 30.0)) return;
        if (adjust(4, ctxCfg.horizontalVelocitySmoothingFactor, 0.1, 0.0, 5.0)) return;
        if (adjust(5, ctxCfg.verticalVelocitySmoothingFactor, 0.1, 0.0, 5.0)) return;
        if (adjust(6, ctxCfg.cameraSmoothing, 0.1, 0.0, 5.0)) return;
    }

    // Footer buttons (3 rows inside kFooterH)
    float const footerY = panel.y1 - kFooterH + 4.f;
    float const halfW   = (kPanelW - 2.f * kPad - kGap) * 0.5f;

    // Row A: Presets (Upstream Default | PvP No-Smooth)
    Rect const btnUpstream{panel.x0 + kPad, footerY, panel.x0 + kPad + halfW, footerY + kBtnH};
    Rect const btnPvp{btnUpstream.x1 + kGap, footerY, panel.x1 - kPad, footerY + kBtnH};
    if (btnUpstream.contains(mx, my)) {
        co::ConfigData::applyUpstreamDefaultPreset(cfg);
        changed          = true;
        resetIntegrators = true;
        setStatus("Applied Upstream Default preset");
        return;
    }
    if (btnPvp.contains(mx, my)) {
        co::ConfigData::applyPvpNoSmoothingPreset(cfg);
        changed = true;
        setStatus("Applied PvP / No Smoothing preset (cameraSmoothing=0)");
        return;
    }

    // Row B: Menu Key | Reload TOML | Close
    float const rowBY = footerY + kBtnH + kGap;
    float const thirdW = (kPanelW - 2.f * kPad - 2.f * kGap) / 3.f;
    Rect const  btnKey{panel.x0 + kPad, rowBY, panel.x0 + kPad + thirdW, rowBY + kBtnH};
    Rect const  btnReload{btnKey.x1 + kGap, rowBY, btnKey.x1 + kGap + thirdW, rowBY + kBtnH};
    Rect const  btnClose{btnReload.x1 + kGap, rowBY, panel.x1 - kPad, rowBY + kBtnH};

    if (btnKey.contains(mx, my)) {
        mCapturingKey.store(true, std::memory_order_relaxed);
        setStatus("Press key to bind (Backspace=unbind, Esc=cancel)", true);
        return;
    }
    if (btnReload.contains(mx, my)) {
        bool const ok = mCb.reloadFromDisk && mCb.reloadFromDisk();
        setStatus(ok ? "Reloaded cameraoverhaul.toml" : "Reload failed", !ok);
        return;
    }
    if (btnClose.contains(mx, my)) {
        requestClose(true);
        return;
    }
}

void SettingsUi::drawPanel(
    MinecraftUIRenderContext& ctx,
    float                     ox,
    float                     oy,
    Rect const&               panel,
    float                     mx,
    float                     my,
    co::ConfigData const&     cfg
) {
    // Panel background & border
    drawFill(ctx, panel.x0, panel.y0, panel.x1, panel.y1, ox, oy, kBgColor, 0.90f);
    drawOutline(ctx, panel.x0, panel.y0, panel.x1, panel.y1, ox, oy, kBorder, 0.85f);

    // Header
    drawFill(ctx, panel.x0, panel.y0, panel.x1, panel.y0 + kTitleH, ox, oy, kCardColor, 0.95f);
    drawText(ctx, panel.x0 + kPad, panel.y0 + 5.f, kPanelW - 30.f, 12.f, ox, oy,
             "CameraOverhaul v" CO_MOD_VERSION "  (Shift+Click = x5)", kTextMain, ::ui::TextAlignment::Left, 0.85f);

    Rect const closeX{panel.x1 - 18.f, panel.y0 + 3.f, panel.x1 - 4.f, panel.y0 + 17.f};
    drawFill(ctx, closeX.x0, closeX.y0, closeX.x1, closeX.y1, ox, oy, closeX.contains(mx, my) ? kRed : kBtnColor, 0.95f);
    drawText(ctx, closeX.x0, closeX.y0 + 2.f, closeX.w(), closeX.h(), ox, oy, "X", kTextMain, ::ui::TextAlignment::Center, 0.85f);

    // Tabs
    float const tabY = panel.y0 + kTitleH;
    float const tabW = (kPanelW - 2.f * kPad - kGap) * 0.5f;
    Rect const  tabGen{panel.x0 + kPad, tabY, panel.x0 + kPad + tabW, tabY + kTabH};
    Rect const  tabPro{tabGen.x1 + kGap, tabY, panel.x1 - kPad, tabY + kTabH};

    auto drawBtn = [&](Rect const& r, std::string label, bool active, ::mce::Color const* customBg = nullptr) {
        bool const hov = r.contains(mx, my);
        ::mce::Color const& bg = customBg ? *customBg : (active ? (hov ? kAccentHover : kAccent) : (hov ? kBtnHover : kBtnColor));
        drawFill(ctx, r.x0, r.y0, r.x1, r.y1, ox, oy, bg, 0.95f);
        drawOutline(ctx, r.x0, r.y0, r.x1, r.y1, ox, oy, kBorder, active ? 0.9f : 0.45f);
        drawText(ctx, r.x0, r.y0 + 3.f, r.w(), r.h(), ox, oy, std::move(label), kTextMain, ::ui::TextAlignment::Center, 0.8f);
    };

    drawBtn(tabGen, "General", mTab == Tab::General);
    drawBtn(tabPro, "Contexts (6)", mTab == Tab::Profiles);

    float const rowsTop = tabY + kTabH + 6.f;
    float const minusX  = panel.x1 - kPad - 76.f;
    float const plusX   = panel.x1 - kPad - 18.f;
    float const toggleX = panel.x1 - kPad - 54.f;

    auto drawToggleRow = [&](int row, char const* label, bool val) {
        float const y = rowsTop + static_cast<float>(row) * kRowH;
        drawText(ctx, panel.x0 + kPad, y + 3.f, toggleX - panel.x0 - kPad - 4.f, kRowH, ox, oy, label, kTextMain);
        Rect const r{toggleX, y + 1.f, panel.x1 - kPad, y + kRowH - 1.f};
        drawBtn(r, val ? "ON" : "OFF", val, val ? &kGreen : &kRed);
    };

    auto drawValueRow = [&](int row, char const* label, double val) {
        float const y = rowsTop + static_cast<float>(row) * kRowH;
        drawText(ctx, panel.x0 + kPad, y + 3.f, minusX - panel.x0 - kPad - 4.f, kRowH, ox, oy, label, kTextMain);
        Rect const rM{minusX, y + 1.f, minusX + 18.f, y + kRowH - 1.f};
        Rect const rP{plusX,  y + 1.f, plusX  + 18.f, y + kRowH - 1.f};
        drawBtn(rM, "-", false);
        drawText(ctx, rM.x1, y + 3.f, rP.x0 - rM.x1, kRowH, ox, oy, fmtNum(val), kTextMain, ::ui::TextAlignment::Center, 0.82f);
        drawBtn(rP, "+", false);
    };

    if (mTab == Tab::General) {
        drawToggleRow(0, "Enable Mod",               cfg.general.enabled);
        drawToggleRow(1, "Enable In Third Person",   cfg.general.enableInThirdPerson);
        drawValueRow (2, "Mouselook Roll Intensity", cfg.general.turningRollIntensity);
        drawValueRow (3, "Mouselook Roll Accum.",    cfg.general.turningRollAccumulation);
        drawValueRow (4, "Camera Sway Intensity",    cfg.general.cameraSwayIntensity);
        drawValueRow (5, "Screen Shake Intensity",   cfg.general.screenShakesMaxIntensity);
        drawValueRow (6, "Explosion Shake Trauma",   cfg.general.explosionTrauma);
        drawValueRow (7, "Hand Swing Shake Trauma",  cfg.general.handSwingTrauma);
    } else {
        float const pillW = (kPanelW - 2.f * kPad - 5.f * 2.f) / 6.f;
        float const py    = rowsTop + 1.f;
        for (int i = 0; i < 6; ++i) {
            float const px = panel.x0 + kPad + static_cast<float>(i) * (pillW + 2.f);
            drawBtn(Rect{px, py, px + pillW, py + kRowH - 2.f}, kProfileNames[i], mProfileIdx == i);
        }
        auto const& ctxCfg = contextualByIndex(cfg, mProfileIdx);
        drawValueRow(1, "Strafing Roll Factor",     ctxCfg.strafingRollFactor);
        drawValueRow(2, "Forward Velocity Pitch",   ctxCfg.forwardVelocityPitchFactor);
        drawValueRow(3, "Vertical Velocity Pitch",  ctxCfg.verticalVelocityPitchFactor);
        drawValueRow(4, "Horizontal Smooth Factor", ctxCfg.horizontalVelocitySmoothingFactor);
        drawValueRow(5, "Vertical Smooth Factor",   ctxCfg.verticalVelocitySmoothingFactor);
        drawValueRow(6, "Camera Smoothing",         ctxCfg.cameraSmoothing);
    }

    // Footer separator & buttons
    float const footerY = panel.y1 - kFooterH + 4.f;
    drawFill(ctx, panel.x0 + kPad, footerY - 3.f, panel.x1 - kPad, footerY - 2.f, ox, oy, kBorder, 0.5f);

    float const halfW = (kPanelW - 2.f * kPad - kGap) * 0.5f;
    Rect const  btnUpstream{panel.x0 + kPad, footerY, panel.x0 + kPad + halfW, footerY + kBtnH};
    Rect const  btnPvp{btnUpstream.x1 + kGap, footerY, panel.x1 - kPad, footerY + kBtnH};
    drawBtn(btnUpstream, "Upstream Default", !cfg.isPvpNoSmoothingActive());
    drawBtn(btnPvp,      "PvP (No Smooth)",  cfg.isPvpNoSmoothingActive());

    float const rowBY  = footerY + kBtnH + kGap;
    float const thirdW = (kPanelW - 2.f * kPad - 2.f * kGap) / 3.f;
    Rect const  btnKey{panel.x0 + kPad, rowBY, panel.x0 + kPad + thirdW, rowBY + kBtnH};
    Rect const  btnReload{btnKey.x1 + kGap, rowBY, btnKey.x1 + kGap + thirdW, rowBY + kBtnH};
    Rect const  btnClose{btnReload.x1 + kGap, rowBY, panel.x1 - kPad, rowBY + kBtnH};

    std::string keyLabel = mCapturingKey.load(std::memory_order_relaxed)
        ? "[Press Key]"
        : ("Key: " + cfg.client.openMenuKey);
    drawBtn(btnKey,    std::move(keyLabel), mCapturingKey.load(std::memory_order_relaxed));
    drawBtn(btnReload, "Reload TOML",       false);
    drawBtn(btnClose,  "Close (Esc)",       false);

    // Status / hint line
    float const statusY = rowBY + kBtnH + 5.f;
    bool const  showStatus = !mStatusText.empty() && Clock::now() < mStatusUntil;
    std::string bottomText = showStatus
        ? mStatusText
        : "Auto-saved to cameraoverhaul.toml  |  Command: /co";
    drawText(ctx, panel.x0 + kPad, statusY, kPanelW - 2.f * kPad, 12.f, ox, oy,
             std::move(bottomText),
             showStatus ? (mStatusWarn ? kTextWarn : kTextMain) : kTextMuted,
             ::ui::TextAlignment::Center, 0.78f);

    ctx.flushText(0.016f, std::nullopt);
}

} // namespace comod
