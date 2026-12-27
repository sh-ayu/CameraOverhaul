// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#include "CameraOverhaulMod.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <variant>

#include <ll/api/memory/Hook.h>
#include <ll/api/service/TargetedBedrock.h>

#include <mc/client/game/ClientInstance.h>
#include <mc/client/game/IMinecraftGame.h>
#include <mc/client/gui/GuiData.h>
#include <mc/client/network/ClientNetworkHandler.h>
#include <mc/client/options/IOptionRegistry.h>
#include <mc/client/player/LocalPlayer.h>
#include <mc/client/renderer/game/LevelRenderer.h>
#include <mc/client/renderer/game/LevelRendererPlayer.h>
#include <mc/deps/core/math/Vec3.h>
#include <mc/deps/renderer/Camera.h>
#include <mc/deps/shared_types/legacy/LevelEvent.h>
#include <mc/network/LoopbackPacketSender.h>
#include <mc/network/MinecraftPacketIds.h>
#include <mc/network/NetworkIdentifier.h>
#include <mc/network/Packet.h>
#include <mc/network/packet/CommandRequestPacket.h>
#include <mc/network/packet/LevelEventPacket.h>
#include <mc/network/packet/TextPacket.h>
#include <mc/world/actor/Actor.h>
#include <mc/world/actor/ActorCategory.h>
#include <mc/world/actor/ActorSwingSource.h>
#include <mc/world/actor/global/LightningBolt.h>
#include <mc/world/item/HandSlot.h>
#include <mc/world/level/Explosion.h>

#include "core/CommandParser.hpp"
#include "core/ConfigToml.hpp"
#include "core/ViewMatrixMath.hpp"
#include "mod/LLCompat.h"

#ifndef CO_MOD_VERSION
#define CO_MOD_VERSION "2.0.7"
#endif

namespace comod {
namespace {

constexpr double  kMaxFrameDeltaSec   = 0.25;
constexpr double  kSameFrameCapSec    = 0.0015;
constexpr int64_t kHotReloadPeriodMs  = 1000;

// 1) CameraMixin + GameRendererMixin equivalent:
//    Hooks LevelRendererPlayer::setupCamera (MCAPI) at Low priority so relative offsets
//    layer cleanly after vanilla setup (and before PearlTrajectory's Highest readback).
LL_TYPE_INSTANCE_HOOK(
    CoSetupCameraHook,
    ll::memory::HookPriority::Low,
    LevelRendererPlayer,
    &LevelRendererPlayer::setupCamera,
    void,
    ::mce::Camera& camera,
    float          alpha
) {
    origin(camera, alpha);
    try {
        CameraOverhaulMod::getInstance().onSetupCamera(this, camera, alpha);
    } catch (...) {
    }
}

// 2) LocalPlayerMixin equivalent:
//    Hooks LocalPlayer::$swing (MCAPI) to trigger subtle hand-swing screen shake and notify action.
LL_TYPE_INSTANCE_HOOK(
    CoLocalPlayerSwingHook,
    ll::memory::HookPriority::Normal,
    LocalPlayer,
    &LocalPlayer::$swing,
    bool,
    ::ActorSwingSource swingSource,
    ::HandSlot         handSlot
) {
    bool const result = origin(swingSource, handSlot);
    try {
        CameraOverhaulMod::getInstance().onLocalPlayerSwing(this);
    } catch (...) {
    }
    return result;
}

// 3a) ExplosionMixin equivalent (local / singleplayer server):
//     Hooks Explosion::explode (MCAPI) to trigger distance-attenuated explosion screen shake.
LL_TYPE_INSTANCE_HOOK(
    CoExplosionHook,
    ll::memory::HookPriority::Normal,
    Explosion,
    &Explosion::explode,
    bool,
    ::IRandom& random
) {
    bool const result = origin(random);
    try {
        CameraOverhaulMod::getInstance().onExplosion(this);
    } catch (...) {
    }
    return result;
}

// 3b) ExplosionMixin equivalent (remote / multiplayer client):
//     Hooks ClientNetworkHandler::$handle(LevelEventPacket) (MCAPI) to catch explosion particles.
LL_TYPE_INSTANCE_HOOK(
    CoLevelEventHook,
    ll::memory::HookPriority::Normal,
    ClientNetworkHandler,
    &ClientNetworkHandler::$handle,
    void,
    ::NetworkIdentifier const& source,
    ::LevelEventPacket const&  packet
) {
    origin(source, packet);
    try {
        CameraOverhaulMod::getInstance().onLevelEventPacket(packet);
    } catch (...) {
    }
}

// 4) LightningBoltMixin equivalent:
//    Hooks LightningBolt::$normalTick (MCAPI) to trigger close explosion + long-range thunder shakes.
LL_TYPE_INSTANCE_HOOK(
    CoLightningTickHook,
    ll::memory::HookPriority::Normal,
    LightningBolt,
    &LightningBolt::$normalTick,
    void
) {
    origin();
    try {
        CameraOverhaulMod::getInstance().onLightningBoltTick(this);
    } catch (...) {
    }
}

// 5) Client-side command interception (/cameraoverhaul, /co, .cameraoverhaul, .co):
//    Works identically in singleplayer and on remote multiplayer servers without sending anything to the server.
LL_TYPE_INSTANCE_HOOK(
    CoSendToServerHook,
    ll::memory::HookPriority::Normal,
    LoopbackPacketSender,
    &LoopbackPacketSender::$sendToServer,
    void,
    ::Packet& packet
) {
    try {
        if (CameraOverhaulMod::getInstance().onSendToServerPacket(packet)) {
            return;
        }
    } catch (...) {
    }
    origin(packet);
}

std::atomic<bool> g_setupHookInstalled{false};
std::atomic<bool> g_swingHookInstalled{false};
std::atomic<bool> g_explosionHookInstalled{false};
std::atomic<bool> g_levelEventHookInstalled{false};
std::atomic<bool> g_lightningHookInstalled{false};
std::atomic<bool> g_sendToServerHookInstalled{false};

co::ViewMatrixRows fromGlmMat4(::glm::mat4x4 const& m) noexcept {
    co::ViewMatrixRows rows{};
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            rows.m[row][col] = static_cast<double>(m[col][row]);
        }
    }
    return rows;
}

::glm::mat4x4 toGlmMat4(co::ViewMatrixRows const& rows) noexcept {
    ::glm::mat4x4 m{};
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            m[col][row] = static_cast<float>(rows.m[row][col]);
        }
    }
    return m;
}

bool mat4NearlyEqual(::glm::mat4x4 const& a, ::glm::mat4x4 const& b, float eps = 1e-3f) noexcept {
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float const d = a[col][row] - b[col][row];
            if (!std::isfinite(d) || std::abs(d) > eps) return false;
        }
    }
    return true;
}

void writeCameraBasisAndMatrix(
    ::mce::Camera&            cam,
    co::ViewMatrixRows const& viewRows,
    co::CameraBasis const&    basis
) {
    cam.mRight = ::glm::vec3(
        static_cast<float>(basis.right.x),
        static_cast<float>(basis.right.y),
        static_cast<float>(basis.right.z)
    );
    cam.mUp = ::glm::vec3(
        static_cast<float>(basis.up.x),
        static_cast<float>(basis.up.y),
        static_cast<float>(basis.up.z)
    );
    cam.mForward = ::glm::vec3(
        static_cast<float>(basis.forward.x),
        static_cast<float>(basis.forward.y),
        static_cast<float>(basis.forward.z)
    );
    llcompat::raw(cam.viewMatrixStack).getTop()._m = toGlmMat4(viewRows);
    cam.updateViewMatrixDependencies();
}

co::CameraContext::Perspective mapPerspective(int raw) noexcept {
    switch (raw) {
    case 1:  return co::CameraContext::Perspective::THIRD_PERSON;
    case 2:  return co::CameraContext::Perspective::THIRD_PERSON_REVERSE;
    default: return co::CameraContext::Perspective::FIRST_PERSON;
    }
}

std::string extractTextPacketMessage(::TextPacket const& pkt) {
    return std::visit(
        [](auto const& body) -> std::string {
            return llcompat::raw(body.mMessage);
        },
        llcompat::raw(pkt.mBody)
    );
}

} // namespace

CameraOverhaulMod& CameraOverhaulMod::getInstance() {
    static CameraOverhaulMod instance;
    return instance;
}

void CameraOverhaulMod::saveConfigIoLocked(co::ConfigData const& cfg) noexcept {
    try {
        if (mConfigPath.empty()) return;
        const std::string serialized = co::serializeConfigToml(cfg);
        if (serialized.empty()) return;

        std::error_code ec;
        std::filesystem::create_directories(mConfigPath.parent_path(), ec);

        std::filesystem::path tmpPath = mConfigPath;
        tmpPath += ".tmp";

        bool written = false;
        {
            std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
            if (out) {
                out.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
                out.flush();
                written = out.good();
            }
        }
        if (!written) {
            std::filesystem::remove(tmpPath, ec);
            return;
        }

        std::filesystem::rename(tmpPath, mConfigPath, ec);
        if (ec) {
            std::error_code rmEc;
            std::filesystem::remove(tmpPath, rmEc);
            return;
        }

        auto wt = std::filesystem::last_write_time(mConfigPath, ec);
        if (!ec) {
            mLastConfigWriteTime = wt;
            mHasConfigWriteTime  = true;
            mSyncWriteTimeOnly   = false;
        } else {
            mSyncWriteTimeOnly = true;
        }
    } catch (...) {
    }
}

void CameraOverhaulMod::loadAndSaveConfig() noexcept {
    auto selfShared = mSelfWeak.lock();
    try {
        std::lock_guard<std::mutex> ioLock(mConfigIoMutex);
        co::ConfigData cfg{};
        std::string    notes;
        bool           loadedFromFile = false;
        bool           needsSave      = true;

        if (selfShared) {
            std::filesystem::path cfgDir = selfShared->getConfigDir();
            std::error_code       ec;
            std::filesystem::create_directories(cfgDir, ec);
            mConfigPath = cfgDir / "cameraoverhaul.toml";

            if (std::filesystem::exists(mConfigPath, ec) && !ec) {
                std::ifstream in(mConfigPath, std::ios::binary);
                if (in) {
                    std::ostringstream ss;
                    ss << in.rdbuf();
                    auto parsed    = co::parseConfigToml(ss.str());
                    cfg            = parsed.config;
                    notes          = parsed.notes;
                    loadedFromFile = true;
                    needsSave      = parsed.resetForVersion || !parsed.ok || parsed.missingKeys;
                }
            }
        }

        int const keyCode = std::max(0, co::keyCodeFromName(cfg.client.openMenuKey));
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            mConfig = cfg;
            ++mConfigGeneration;
        }
        if (needsSave) {
            saveConfigIoLocked(cfg);
        } else if (!mConfigPath.empty()) {
            std::error_code ec;
            auto wt = std::filesystem::last_write_time(mConfigPath, ec);
            if (!ec) {
                mLastConfigWriteTime = wt;
                mHasConfigWriteTime  = true;
                mSyncWriteTimeOnly   = false;
            }
        }
        mOpenMenuKeyCode.store(keyCode, std::memory_order_relaxed);
        mAutoReloadConfig.store(cfg.client.autoReloadConfig, std::memory_order_relaxed);

        if (selfShared) {
            selfShared->getLogger().info(
                "CameraOverhaul config {} ({}; enabled={}, thirdPerson={}, menuKey={}, autoReload={}{})",
                loadedFromFile ? (needsSave ? "loaded+migrated" : "loaded") : "created",
                mConfigPath.string(),
                cfg.general.enabled ? "true" : "false",
                cfg.general.enableInThirdPerson ? "true" : "false",
                cfg.client.openMenuKey,
                cfg.client.autoReloadConfig ? "true" : "false",
                notes.empty() ? "" : ("; " + notes)
            );
        }
    } catch (...) {
        if (selfShared) {
            try {
                selfShared->getLogger().warn("CameraOverhaul: failed to load/save config, using defaults");
            } catch (...) {
            }
        }
    }
}

co::ConfigData CameraOverhaulMod::getConfigSnapshot() const noexcept {
    std::lock_guard<std::mutex> lock(mStateMutex);
    return mConfig;
}

void CameraOverhaulMod::applyConfigAndSave(co::ConfigData const& cfg, bool resetIntegrators) noexcept {
    struct PendingSaveGuard {
        std::atomic<int>& count;
        explicit PendingSaveGuard(std::atomic<int>& c) noexcept : count(c) {
            count.fetch_add(1, std::memory_order_acq_rel);
        }
        ~PendingSaveGuard() noexcept {
            count.fetch_sub(1, std::memory_order_acq_rel);
        }
    } pendingGuard{mPendingSaves};

    int const keyCode = std::max(0, co::keyCodeFromName(cfg.client.openMenuKey));
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mConfig = cfg;
        ++mConfigGeneration;
        if (resetIntegrators) {
            mCameraSystem.reset();
            mLastAppliedOffset.set(0.0);
        }
    }
    mOpenMenuKeyCode.store(keyCode, std::memory_order_relaxed);
    mAutoReloadConfig.store(cfg.client.autoReloadConfig, std::memory_order_relaxed);

    try {
        std::lock_guard<std::mutex> ioLock(mConfigIoMutex);
        co::ConfigData const latestCfg = getConfigSnapshot();
        saveConfigIoLocked(latestCfg);
    } catch (...) {
    }
}

bool CameraOverhaulMod::reloadConfigFromDisk(bool logChanges) noexcept {
    try {
        std::lock_guard<std::mutex> ioLock(mConfigIoMutex);
        return reloadConfigFromDiskIoLocked(logChanges, false);
    } catch (...) {
        return false;
    }
}

bool CameraOverhaulMod::reloadConfigFromDiskIoLocked(bool logChanges, bool onlyIfUnchanged) noexcept {
    try {
        if (mConfigPath.empty()) return false;
        uint64_t genBefore = 0;
        if (onlyIfUnchanged) {
            std::lock_guard<std::mutex> lock(mStateMutex);
            genBefore = mConfigGeneration;
        }

        std::error_code ec;
        if (!std::filesystem::exists(mConfigPath, ec) || ec) return false;

        std::ifstream in(mConfigPath, std::ios::binary);
        if (!in) return false;
        std::ostringstream ss;
        ss << in.rdbuf();
        auto parsed = co::parseConfigToml(ss.str());
        auto wt     = std::filesystem::last_write_time(mConfigPath, ec);

        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            if (onlyIfUnchanged &&
                (mConfigGeneration != genBefore || mPendingSaves.load(std::memory_order_acquire) > 0)) {
                return false;
            }
            // A mistyped value keeps the value currently in effect instead of reverting to its default.
            // Resolved under the state lock so it is restored from exactly the config being replaced.
            co::restoreInvalidKeys(parsed.config, mConfig, parsed.invalidKeysMask);
            mConfig = parsed.config;
            ++mConfigGeneration;
        }
        int const keyCode = std::max(0, co::keyCodeFromName(parsed.config.client.openMenuKey));
        if (!ec) {
            mLastConfigWriteTime = wt;
            mHasConfigWriteTime  = true;
            mSyncWriteTimeOnly   = false;
        }
        mOpenMenuKeyCode.store(keyCode, std::memory_order_relaxed);
        mAutoReloadConfig.store(parsed.config.client.autoReloadConfig, std::memory_order_relaxed);

        if (!parsed.notes.empty() && !mShutdown.load(std::memory_order_acquire)) {
            if (auto selfShared = mSelfWeak.lock()) {
                selfShared->getLogger().warn(
                    "CameraOverhaul: problems in {} ({}){}",
                    mConfigPath.string(),
                    parsed.notes,
                    parsed.invalidKeysMask != 0 ? "; invalid values kept their previous setting" : ""
                );
            }
        }
        if (logChanges && !mShutdown.load(std::memory_order_acquire)) {
            if (auto selfShared = mSelfWeak.lock()) {
                selfShared->getLogger().info(
                    "CameraOverhaul: hot-reloaded config (enabled={}, thirdPerson={}, menuKey={})",
                    parsed.config.general.enabled ? "true" : "false",
                    parsed.config.general.enableInThirdPerson ? "true" : "false",
                    parsed.config.client.openMenuKey
                );
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

void CameraOverhaulMod::pollConfigHotReload() noexcept {
    if (!mAutoReloadConfig.load(std::memory_order_relaxed)) return;
    if (mPendingSaves.load(std::memory_order_acquire) > 0) return;

    auto const nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
    int64_t lastMs = mLastHotReloadCheckMs.load(std::memory_order_relaxed);
    if (nowMs - lastMs < kHotReloadPeriodMs) return;
    if (!mLastHotReloadCheckMs.compare_exchange_strong(lastMs, nowMs, std::memory_order_relaxed)) return;

    try {
        std::unique_lock<std::mutex> ioLock(mConfigIoMutex, std::try_to_lock);
        if (!ioLock.owns_lock() || mConfigPath.empty()) return;
        if (mPendingSaves.load(std::memory_order_acquire) > 0) return;

        std::error_code ec;
        auto const wt = std::filesystem::last_write_time(mConfigPath, ec);
        if (ec) return;

        if (mSyncWriteTimeOnly) {
            mLastConfigWriteTime = wt;
            mHasConfigWriteTime  = true;
            mSyncWriteTimeOnly   = false;
            return;
        }

        if (!mHasConfigWriteTime || wt != mLastConfigWriteTime) {
            reloadConfigFromDiskIoLocked(true, true);
        }
    } catch (...) {
    }
}

void CameraOverhaulMod::sendLocalChatMessage(std::string const& msg) noexcept {
    try {
        auto clientRef = ll::service::getClientInstance();
        if (!clientRef.has_value()) return;
        auto gui = clientRef->getGuiData();
        gui->displayClientMessage(msg, std::nullopt, false);
    } catch (...) {
    }
}

double CameraOverhaulMod::currentAccumulatedTimeLocked() noexcept {
    auto const now = std::chrono::steady_clock::now();
    if (!mClockInit) {
        mPrevTime        = now;
        mClockInit       = true;
        mAccumulatedTime = 0.0;
        return 0.0;
    }
    const double dt = std::chrono::duration<double>(now - mPrevTime).count();
    if (std::isfinite(dt) && dt > 0.0) {
        return mAccumulatedTime + (dt < kMaxFrameDeltaSec ? dt : kMaxFrameDeltaSec);
    }
    return mAccumulatedTime;
}

double CameraOverhaulMod::stepClockLocked(
    std::chrono::steady_clock::time_point now,
    double&                               outDeltaTime
) noexcept {
    if (!mClockInit) {
        mPrevTime        = now;
        mClockInit       = true;
        mAccumulatedTime = 0.0;
        outDeltaTime     = 1.0 / 60.0;
        return 0.0;
    }
    double dt = std::chrono::duration<double>(now - mPrevTime).count();
    mPrevTime = now;
    if (!std::isfinite(dt) || dt < 0.0) dt = 0.0;
    if (dt > kMaxFrameDeltaSec) dt = kMaxFrameDeltaSec;
    mAccumulatedTime += dt;
    outDeltaTime      = dt;
    return mAccumulatedTime;
}

void CameraOverhaulMod::resetWorldStateLocked() noexcept {
    mCameraSystem.reset();
    mScreenShakes.clear();
    mSeenLightningBolts.clear();
    mHandSwingShakeHandle = 0;
    mLastPlayer           = nullptr;
    mLastRenderer         = nullptr;
    mLastFrameId          = 0;
    mHasLastFrame         = false;
    mLastAppliedOffset.set(0.0);
    mClockInit            = false;
    mAccumulatedTime      = 0.0;
}

bool CameraOverhaulMod::load() {
    try {
        loadAndSaveConfig();
        mLoaded.store(true, std::memory_order_release);
        if (auto selfShared = mSelfWeak.lock()) {
            selfShared->getLogger().info(
                "CameraOverhaul v" CO_MOD_VERSION " (LeviLamina client faithful port, GPL-3.0) loaded"
            );
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool CameraOverhaulMod::enable() {
    auto selfShared = mSelfWeak.lock();
    if (!mLoaded.load(std::memory_order_acquire) || !selfShared) return false;
    try {
        mShutdown.store(true, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            resetWorldStateLocked();
        }
        mLastHotReloadCheckMs.store(0, std::memory_order_relaxed);

        // Install required setupCamera hook first; fail and roll back cleanly if unavailable.
        if (!g_setupHookInstalled.load(std::memory_order_acquire)) {
            g_setupHookInstalled.store(CoSetupCameraHook::hook() == 0, std::memory_order_release);
        }
        if (!g_setupHookInstalled.load(std::memory_order_acquire)) {
            selfShared->getLogger().error("CameraOverhaul: failed to hook LevelRendererPlayer::setupCamera");
            disable();
            return false;
        }

        if (!g_swingHookInstalled.load(std::memory_order_acquire)) {
            g_swingHookInstalled.store(CoLocalPlayerSwingHook::hook() == 0, std::memory_order_release);
        }
        if (!g_explosionHookInstalled.load(std::memory_order_acquire)) {
            g_explosionHookInstalled.store(CoExplosionHook::hook() == 0, std::memory_order_release);
        }
        if (!g_levelEventHookInstalled.load(std::memory_order_acquire)) {
            g_levelEventHookInstalled.store(CoLevelEventHook::hook() == 0, std::memory_order_release);
        }
        if (!g_lightningHookInstalled.load(std::memory_order_acquire)) {
            g_lightningHookInstalled.store(CoLightningTickHook::hook() == 0, std::memory_order_release);
        }
        if (!g_sendToServerHookInstalled.load(std::memory_order_acquire)) {
            g_sendToServerHookInstalled.store(CoSendToServerHook::hook() == 0, std::memory_order_release);
        }

        SettingsUi::Callbacks cb{};
        cb.getConfig        = [this]() { return getConfigSnapshot(); };
        cb.setConfigAndSave = [this](co::ConfigData const& c, bool reset) { applyConfigAndSave(c, reset); };
        cb.reloadFromDisk   = [this]() { return reloadConfigFromDisk(true); };
        cb.getOpenKeyCode   = [this]() { return openMenuKeyCode(); };
        bool const uiOk     = mSettingsUi.enable(selfShared, std::move(cb));

        mShutdown.store(false, std::memory_order_release);

        selfShared->getLogger().info(
            "CameraOverhaul enabled (hooks: setupCamera={}, swing={}, explode={}, levelEvent={}, lightning={}, cmd={}, ui={}; use /co or /cameraoverhaul)",
            g_setupHookInstalled.load(std::memory_order_acquire) ? "ok" : "fail",
            g_swingHookInstalled.load(std::memory_order_acquire) ? "ok" : "fail",
            g_explosionHookInstalled.load(std::memory_order_acquire) ? "ok" : "fail",
            g_levelEventHookInstalled.load(std::memory_order_acquire) ? "ok" : "fail",
            g_lightningHookInstalled.load(std::memory_order_acquire) ? "ok" : "fail",
            g_sendToServerHookInstalled.load(std::memory_order_acquire) ? "ok" : "fail",
            uiOk ? "ok" : "fail"
        );

        return true;
    } catch (...) {
        disable();
        return false;
    }
}

bool CameraOverhaulMod::disable() {
    mShutdown.store(true, std::memory_order_release);

    mSettingsUi.disable();

    if (g_sendToServerHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        try { CoSendToServerHook::unhook(); } catch (...) {}
    }
    if (g_lightningHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        try { CoLightningTickHook::unhook(); } catch (...) {}
    }
    if (g_levelEventHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        try { CoLevelEventHook::unhook(); } catch (...) {}
    }
    if (g_explosionHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        try { CoExplosionHook::unhook(); } catch (...) {}
    }
    if (g_swingHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        try { CoLocalPlayerSwingHook::unhook(); } catch (...) {}
    }
    if (g_setupHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        try { CoSetupCameraHook::unhook(); } catch (...) {}
    }

    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        resetWorldStateLocked();
    }
    return true;
}

bool CameraOverhaulMod::onSendToServerPacket(::Packet const& packet) noexcept {
    try {
        if (mShutdown.load(std::memory_order_acquire)) return false;

        std::string text;
        auto const  pid = packet.getId();
        if (pid == ::MinecraftPacketIds::CommandRequest) {
            auto const& cmdPkt = static_cast<::CommandRequestPacket const&>(packet);
            text               = llcompat::raw(cmdPkt.mCommand);
        } else if (pid == ::MinecraftPacketIds::Text) {
            auto const& txtPkt = static_cast<::TextPacket const&>(packet);
            text               = extractTextPacketMessage(txtPkt);
        } else {
            return false;
        }

        co::ParsedCommand const parsed = co::parseClientCommand(text);
        if (parsed.kind == co::CommandKind::NotOurs) return false;

        switch (parsed.kind) {
        case co::CommandKind::OpenUi:
            mSettingsUi.requestOpen();
            sendLocalChatMessage("§b[CameraOverhaul]§r Opening settings UI...");
            return true;

        case co::CommandKind::SetEnabled: {
            auto cfg            = getConfigSnapshot();
            cfg.general.enabled = parsed.boolArg;
            applyConfigAndSave(cfg, true);
            sendLocalChatMessage(
                std::string("§b[CameraOverhaul]§r Effects ") + (cfg.general.enabled ? "§aENABLED" : "§cDISABLED")
            );
            return true;
        }

        case co::CommandKind::ToggleEnabled: {
            auto cfg            = getConfigSnapshot();
            cfg.general.enabled = !cfg.general.enabled;
            applyConfigAndSave(cfg, true);
            sendLocalChatMessage(
                std::string("§b[CameraOverhaul]§r Effects ") + (cfg.general.enabled ? "§aENABLED" : "§cDISABLED")
            );
            return true;
        }

        case co::CommandKind::ReloadConfig: {
            bool const ok = reloadConfigFromDisk(true);
            sendLocalChatMessage(
                ok ? "§b[CameraOverhaul]§r Reloaded cameraoverhaul.toml"
                   : "§b[CameraOverhaul]§r §cFailed to reload cameraoverhaul.toml"
            );
            return true;
        }

        case co::CommandKind::PresetUpstream: {
            auto cfg = getConfigSnapshot();
            co::ConfigData::applyUpstreamDefaultPreset(cfg);
            applyConfigAndSave(cfg, true);
            sendLocalChatMessage("§b[CameraOverhaul]§r Applied §eUpstream Default§r preset.");
            return true;
        }

        case co::CommandKind::PresetPvp: {
            auto cfg = getConfigSnapshot();
            co::ConfigData::applyPvpNoSmoothingPreset(cfg);
            applyConfigAndSave(cfg, false);
            sendLocalChatMessage("§b[CameraOverhaul]§r Applied §ePvP / No Smoothing§r preset (cameraSmoothing=0).");
            return true;
        }

        case co::CommandKind::SetOpenKey: {
            auto cfg               = getConfigSnapshot();
            cfg.client.openMenuKey = parsed.keyNameArg;
            applyConfigAndSave(cfg, false);
            sendLocalChatMessage("§b[CameraOverhaul]§r Menu hotkey set to §e" + parsed.keyNameArg);
            return true;
        }

        case co::CommandKind::Help:
            sendLocalChatMessage(
                "§b[CameraOverhaul]§r Commands (/co or /cameraoverhaul):\n"
                "  §e/co§r - Open settings UI\n"
                "  §e/co on|off|toggle§r - Enable/disable effects\n"
                "  §e/co preset default|pvp§r - Switch smoothing preset\n"
                "  §e/co key <F1-F24|A-Z|none>§r - Set optional UI hotkey\n"
                "  §e/co reload§r - Reload cameraoverhaul.toml"
            );
            return true;

        case co::CommandKind::InvalidUsage:
            sendLocalChatMessage("§b[CameraOverhaul]§r §c" + parsed.errorMsg);
            return true;

        case co::CommandKind::NotOurs:
            return false;
        }
    } catch (...) {
    }
    return false;
}

void CameraOverhaulMod::onSetupCamera(
    ::LevelRendererPlayer* self,
    ::mce::Camera&         camera,
    float                  alpha
) noexcept {
    try {
        if (mShutdown.load(std::memory_order_acquire)) return;
        if (!self) return;

        pollConfigHotReload();

        // 1) Resolve ClientInstance / LocalPlayer / in-game state.
        auto clientRef = ll::service::getClientInstance();
        if (!clientRef.has_value()) return;
        ::ClientInstance& client = clientRef.value();

        ::LocalPlayer* player = client.getLocalPlayer();
        bool const     inGame = player != nullptr && client.getMinecraftGame().isInGame();
        if (!inGame) {
            std::lock_guard<std::mutex> lock(mStateMutex);
            if (mLastPlayer != nullptr || mLastRenderer != nullptr) {
                resetWorldStateLocked();
            }
            return;
        }

        // Only affect the active client player renderer.
        ::LevelRenderer* lr = client.getLevelRenderer();
        if (!lr) return;
        std::shared_ptr<::LevelRendererPlayer> currentLrp = lr->mLevelRendererPlayer;
        if (!currentLrp || currentLrp.get() != self) return;

        if (llcompat::raw(llcompat::raw(camera.viewMatrixStack).stack).empty()) return;

        // 2) Extract vanilla view matrix & camera position.
        co::ViewMatrixRows const localVanilla = fromGlmMat4(llcompat::raw(llcompat::raw(camera.viewMatrixStack).top()._m));
        ::mce::Camera& wc      = llcompat::raw(self->mWorldSpaceCamera);
        bool const     isWorld = (&camera == &wc);

        ::Vec3 const camPosRaw = llcompat::raw(self->mCameraPos);
        co::Vec3d    camPos{
            static_cast<double>(camPosRaw.x),
            static_cast<double>(camPosRaw.y),
            static_cast<double>(camPosRaw.z),
        };
        if (!camPos.isFinite()) {
            ::glm::vec3 const wp = llcompat::raw(wc.mPosition);
            camPos               = {static_cast<double>(wp.x), static_cast<double>(wp.y), static_cast<double>(wp.z)};
        }

        // 3) Gather faithful CameraContext (matching upstream CameraMixin.java).
        ::Actor* cameraActor = nullptr;
        try {
            cameraActor = client.getCameraActor();
        } catch (...) {
            cameraActor = nullptr;
        }
        if (!cameraActor) cameraActor = player;

        int rawPerspective = 0;
        try {
            rawPerspective = client.getOptions().getPlayerViewPerspective();
        } catch (...) {
            rawPerspective = 0;
        }
        co::CameraContext::Perspective const perspective = mapPerspective(rawPerspective);

        // Extract base pitch/yaw directly from the render-rate vanilla view matrix so it stays
        // 100% phase-locked with the live rendered camera.
        double basePitchDeg = 0.0;
        double baseYawDeg   = 0.0;
        if (!co::extractPitchYawDeg(localVanilla, basePitchDeg, baseYawDeg)) return;

        ::Actor* vehicle = nullptr;
        try {
            vehicle = cameraActor->getVehicle();
        } catch (...) {
            vehicle = nullptr;
        }
        ::Actor* const controlled = vehicle ? vehicle : cameraActor;

        co::CameraContext ctx{};
        ctx.isRiding        = (vehicle != nullptr);
        ctx.isRidingVehicle = vehicle != nullptr &&
            (vehicle->hasCategory(::ActorCategory::Minecart) || vehicle->hasCategory(::ActorCategory::Boat));
        ctx.isRidingMount   = vehicle != nullptr && !ctx.isRidingVehicle &&
            vehicle->hasCategory(::ActorCategory::Animal);

        if (auto const* sv = llcompat::raw(controlled->mBuiltInComponents).mStateVectorComponent.get()) {
            ::Vec3 const& rawDelta = llcompat::raw(sv->mPosDelta);
            co::Vec3d     v{
                static_cast<double>(rawDelta.x),
                static_cast<double>(rawDelta.y),
                static_cast<double>(rawDelta.z),
            };
            // Fallback to tick displacement (mPos - mPosPrev) when a vehicle/remote-driven actor
            // updates position without populating mPosDelta on the client.
            if (!v.isFinite() || co::dot(v, v) < 1e-10) {
                ::Vec3 const& curPos  = llcompat::raw(sv->mPos);
                ::Vec3 const& prevPos = llcompat::raw(sv->mPosPrev);
                co::Vec3d const disp{
                    static_cast<double>(curPos.x - prevPos.x),
                    static_cast<double>(curPos.y - prevPos.y),
                    static_cast<double>(curPos.z - prevPos.z),
                };
                if (disp.isFinite()) {
                    const double dispSq = co::dot(disp, disp);
                    if (dispSq > 1e-10 && dispSq < 25.0) {
                        v = disp;
                    }
                }
            }
            if (v.isFinite()) ctx.velocity = v;
        }

        ctx.transform.position = camPos;
        ctx.transform.eulerRot = {basePitchDeg, baseYawDeg, 0.0};
        ctx.perspective        = perspective;

        ctx.isFlying    = cameraActor->isGliding();
        ctx.isSwimming  = cameraActor->isSwimming();
        ctx.isSprinting = cameraActor->isSprinting();

        bool paused = false;
        try {
            paused = client.isShowingPauseScreen() || client.isShowingLoadingScreen();
        } catch (...) {
            paused = false;
        }

        uint32_t const frameId = self->mFrameID;

        // 4) Step CameraSystem + ScreenShakes under state mutex.
        co::Vec3d appliedOffset{};
        bool      shouldApply = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            if (mShutdown.load(std::memory_order_acquire)) return;

            if (mLastPlayer != player || mLastRenderer != self) {
                resetWorldStateLocked();
                mLastPlayer   = player;
                mLastRenderer = self;
            }

            if (!mConfig.general.enabled ||
                (!mConfig.general.enableInThirdPerson &&
                 ctx.perspective != co::CameraContext::Perspective::FIRST_PERSON)) {
                mLastAppliedOffset.set(0.0);
                return;
            }

            auto const   wallNow   = std::chrono::steady_clock::now();
            double const sincePrev = mClockInit
                ? std::chrono::duration<double>(wallNow - mPrevTime).count()
                : 1.0;

            bool sameFrame = false;
            if (mHasLastFrame) {
                if (frameId != 0 && mLastFrameId != 0) {
                    // Prefer authoritative render frame ID so >667 FPS never skips real frames.
                    sameFrame = (frameId == mLastFrameId) && (sincePrev < 0.05);
                } else {
                    sameFrame = (sincePrev < kSameFrameCapSec);
                }
            }

            if (!sameFrame) {
                if (!paused) {
                    double dt = 0.0;
                    double const now = stepClockLocked(wallNow, dt);
                    mCameraSystem.onCameraUpdate(ctx, mConfig, mScreenShakes, now, dt);
                }
                co::Transform modified = ctx.transform;
                mCameraSystem.modifyCameraTransform(modified, mScreenShakes);

                mLastAppliedOffset = {
                    modified.eulerRot.x - basePitchDeg,
                    modified.eulerRot.y - baseYawDeg,
                    modified.eulerRot.z,
                };
                mLastFrameId  = frameId;
                mHasLastFrame = true;
            }

            appliedOffset = mLastAppliedOffset;
            shouldApply   = appliedOffset.isFinite() &&
                            (std::abs(appliedOffset.x) > 1e-6 ||
                             std::abs(appliedOffset.y) > 1e-6 ||
                             std::abs(appliedOffset.z) > 1e-6);
        }

        if (!shouldApply) return;

        // Compute third-person orbit distance (matches upstream CameraMixin.java applying
        // pitch/yaw BEFORE third-person pullback so the player stays centered on screen).
        double orbitDist = 0.0;
        co::CameraBasis vanillaBasis{};
        if (ctx.perspective != co::CameraContext::Perspective::FIRST_PERSON &&
            co::extractBasis(localVanilla, vanillaBasis)) {
            double distTarget = 0.0;
            double distPlayer = 0.0;
            double curDist    = static_cast<double>(self->currentCameraDist);

            ::Vec3 const tpRaw = llcompat::raw(self->mCameraTargetPos);
            co::Vec3d const targetPos{
                static_cast<double>(tpRaw.x),
                static_cast<double>(tpRaw.y),
                static_cast<double>(tpRaw.z),
            };
            if (targetPos.isFinite() && camPos.isFinite()) {
                distTarget = co::dot(targetPos - camPos, vanillaBasis.forward);
            }
            try {
                float const clampedAlpha = std::isfinite(alpha) ? std::clamp(alpha, 0.0f, 1.0f) : 1.0f;
                ::Vec3 const eyeRaw      = cameraActor->getInterpolatedPosition(clampedAlpha);
                co::Vec3d const eyePos{
                    static_cast<double>(eyeRaw.x),
                    static_cast<double>(eyeRaw.y),
                    static_cast<double>(eyeRaw.z),
                };
                if (eyePos.isFinite() && camPos.isFinite()) {
                    distPlayer = co::dot(eyePos - camPos, vanillaBasis.forward);
                }
            } catch (...) {
            }

            if (std::isfinite(distTarget) && distTarget > 1.05 && distTarget < 32.0) {
                orbitDist = distTarget;
            } else if (std::isfinite(distPlayer) && distPlayer > 0.25 && distPlayer < 32.0) {
                orbitDist = distPlayer;
            } else if (std::isfinite(curDist) && curDist > 0.25 && curDist < 32.0) {
                orbitDist = curDist;
            }
        }

        ::glm::mat4x4 const localGlmBefore = llcompat::raw(llcompat::raw(camera.viewMatrixStack).top()._m);
        ::glm::mat4x4 const rpViewBefore   = llcompat::raw(llcompat::raw(self->mRenderingParameters).mView);
        bool const          rpMatchesLocal = mat4NearlyEqual(rpViewBefore, localGlmBefore);
        bool                rpMatchesWorld = false;
        if (!isWorld && !llcompat::raw(llcompat::raw(wc.viewMatrixStack).stack).empty()) {
            rpMatchesWorld = mat4NearlyEqual(rpViewBefore, llcompat::raw(llcompat::raw(wc.viewMatrixStack).top()._m));
        }

        // 5) Apply rotation offsets (+ third-person orbit) to hooked camera, mWorldSpaceCamera, and mRenderingParameters.
        co::ViewMatrixRows newLocalRows{};
        co::CameraBasis    newLocalBasis{};
        co::Vec3d          deltaCam{};
        if (!co::applyOffsetRotationWithOrbit(
                localVanilla,
                appliedOffset.x,
                appliedOffset.y,
                appliedOffset.z,
                orbitDist,
                newLocalRows,
                newLocalBasis,
                &deltaCam
            )) {
            return;
        }
        writeCameraBasisAndMatrix(camera, newLocalRows, newLocalBasis);

        ::glm::mat4x4 const newLocalGlm = toGlmMat4(newLocalRows);
        ::glm::mat4x4       newWorldGlm = newLocalGlm;

        if (!isWorld && !llcompat::raw(llcompat::raw(wc.viewMatrixStack).stack).empty()) {
            ::glm::vec3 const wcPosRaw = llcompat::raw(wc.mPosition);
            co::Vec3d wcPos{
                static_cast<double>(wcPosRaw.x),
                static_cast<double>(wcPosRaw.y),
                static_cast<double>(wcPosRaw.z),
            };
            if (!wcPos.isFinite() || (co::dot(wcPos, wcPos) < 1e-8 && camPos.isFinite())) {
                wcPos = camPos;
            }
            if (wcPos.isFinite()) {
                co::Vec3d const          wcPosOrbited = wcPos + deltaCam;
                co::ViewMatrixRows const newWorldRows = co::buildWorldViewMatrix(wcPosOrbited, newLocalBasis);
                newWorldGlm                           = toGlmMat4(newWorldRows);
                writeCameraBasisAndMatrix(wc, newWorldRows, newLocalBasis);
            }
        }

        if (rpMatchesLocal) {
            llcompat::raw(self->mRenderingParameters).mView = newLocalGlm;
        } else if (rpMatchesWorld) {
            llcompat::raw(self->mRenderingParameters).mView = newWorldGlm;
        }
    } catch (...) {
    }
}

void CameraOverhaulMod::onLocalPlayerSwing(::LocalPlayer* self) noexcept {
    try {
        if (mShutdown.load(std::memory_order_acquire) || !self) return;

        auto clientRef = ll::service::getClientInstance();
        if (!clientRef.has_value()) return;
        if (clientRef->getLocalPlayer() != self) return;

        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mShutdown.load(std::memory_order_acquire) || !mConfig.general.enabled) return;

        double const now = currentAccumulatedTimeLocked();
        co::ScreenShakes::Params params{};
        params.trauma          = static_cast<float>(mConfig.general.handSwingTrauma);
        params.frequency       = 0.5f;
        params.lengthInSeconds = 0.5f;

        mHandSwingShakeHandle = mScreenShakes.recreateAndSet(mHandSwingShakeHandle, params, now);
        mCameraSystem.notifyOfPlayerAction(now);
    } catch (...) {
    }
}

void CameraOverhaulMod::onExplosion(::Explosion const* explosion) noexcept {
    try {
        if (mShutdown.load(std::memory_order_acquire) || !explosion) return;

        ::Vec3 const pos    = llcompat::raw(explosion->mPos);
        float const  rawRad = explosion->mRadius;
        co::Vec3d const p{static_cast<double>(pos.x), static_cast<double>(pos.y), static_cast<double>(pos.z)};
        if (!p.isFinite()) return;

        float const shakeRadius = (std::isfinite(rawRad) && rawRad > 3.2f) ? (rawRad * 10.0f) : 32.0f;

        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mShutdown.load(std::memory_order_acquire) || !mConfig.general.enabled) return;

        double const now = currentAccumulatedTimeLocked();
        mScreenShakes.spawnExplosionDeduped(
            p,
            shakeRadius,
            static_cast<float>(mConfig.general.explosionTrauma),
            2.0f,
            now
        );
    } catch (...) {
    }
}

void CameraOverhaulMod::onLevelEventPacket(::LevelEventPacket const& packet) noexcept {
    try {
        if (mShutdown.load(std::memory_order_acquire)) return;

        int const eventId = packet.mEventId;
        constexpr int kParticlesExplosion      = static_cast<int>(::SharedTypes::Legacy::LevelEvent::ParticlesExplosion);
        constexpr int kParticlesBlockExplosion = static_cast<int>(::SharedTypes::Legacy::LevelEvent::ParticlesBlockExplosion);
        if (eventId != kParticlesExplosion && eventId != kParticlesBlockExplosion) return;

        ::Vec3 const pos = llcompat::raw(packet.mPos);
        co::Vec3d const p{static_cast<double>(pos.x), static_cast<double>(pos.y), static_cast<double>(pos.z)};
        if (!p.isFinite()) return;

        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mShutdown.load(std::memory_order_acquire) || !mConfig.general.enabled) return;

        double const now = currentAccumulatedTimeLocked();
        mScreenShakes.spawnExplosionDeduped(
            p,
            32.0f,
            static_cast<float>(mConfig.general.explosionTrauma),
            2.0f,
            now
        );
    } catch (...) {
    }
}

void CameraOverhaulMod::onLightningBoltTick(::LightningBolt* bolt) noexcept {
    try {
        if (mShutdown.load(std::memory_order_acquire) || !bolt) return;

        uintptr_t const key  = reinterpret_cast<uintptr_t>(bolt);
        int const       life = bolt->mLife;

        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mShutdown.load(std::memory_order_acquire)) return;

        if (life < 0) {
            mSeenLightningBolts.erase(key);
            return;
        }

        constexpr auto   kLightningExpire       = std::chrono::seconds(10);
        constexpr size_t kMaxSeenLightningBolts = 256;
        auto const       wallNow                = std::chrono::steady_clock::now();

        if (auto it = mSeenLightningBolts.find(key); it != mSeenLightningBolts.end()) {
            if (wallNow - it->second <= kLightningExpire) {
                return;
            }
            // Expired entry with the same pointer address (ABA reuse): treat as a new strike.
            it->second = wallNow;
        } else {
            // Prune expired entries first; only evict the oldest entry if still at capacity.
            for (auto p = mSeenLightningBolts.begin(); p != mSeenLightningBolts.end();) {
                if (wallNow - p->second > kLightningExpire) {
                    p = mSeenLightningBolts.erase(p);
                } else {
                    ++p;
                }
            }
            if (mSeenLightningBolts.size() >= kMaxSeenLightningBolts) {
                auto oldest = mSeenLightningBolts.begin();
                for (auto p = std::next(oldest); p != mSeenLightningBolts.end(); ++p) {
                    if (p->second < oldest->second) oldest = p;
                }
                mSeenLightningBolts.erase(oldest);
            }
            mSeenLightningBolts.emplace(key, wallNow);
        }
        if (!mConfig.general.enabled) return;

        ::Vec3 const& pos = bolt->getPosition();
        co::Vec3d const p{static_cast<double>(pos.x), static_cast<double>(pos.y), static_cast<double>(pos.z)};
        if (!p.isFinite()) return;

        double const now = currentAccumulatedTimeLocked();

        co::ScreenShakes::Params impact{};
        impact.position        = p;
        impact.radius          = 16.0f;
        impact.trauma          = static_cast<float>(mConfig.general.explosionTrauma);
        impact.lengthInSeconds = 3.0f;
        mScreenShakes.spawn(impact, now);

        co::ScreenShakes::Params thunder{};
        thunder.position        = p;
        thunder.radius          = 192.0f;
        thunder.trauma          = static_cast<float>(mConfig.general.thunderTrauma);
        thunder.frequency       = 0.5f;
        thunder.lengthInSeconds = 7.0f;
        mScreenShakes.spawn(thunder, now);
    } catch (...) {
    }
}

} // namespace comod
