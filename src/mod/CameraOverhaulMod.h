// Copyright 2020-2026 Mirsario & Contributors.
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include <ll/api/mod/NativeMod.h>

#include "core/CameraSystem.hpp"
#include "core/ConfigData.hpp"
#include "core/ScreenShakes.hpp"
#include "core/Transform.hpp"
#include "mod/SettingsUi.h"

class Explosion;
class LevelEventPacket;
class LevelRendererPlayer;
class LightningBolt;
class LocalPlayer;
class Packet;
namespace mce { class Camera; }

namespace comod {

class CameraOverhaulMod {
public:
    static CameraOverhaulMod& getInstance();

    void setSelfWeak(std::weak_ptr<ll::mod::NativeMod> weak) noexcept { mSelfWeak = std::move(weak); }

    bool load();
    bool enable();
    bool disable();

    // Hook entry points (called from native detours).
    void onSetupCamera(::LevelRendererPlayer* self, ::mce::Camera& camera, float alpha) noexcept;
    void onLocalPlayerSwing(::LocalPlayer* self) noexcept;
    void onExplosion(::Explosion const* explosion) noexcept;
    void onLevelEventPacket(::LevelEventPacket const& packet) noexcept;
    void onLightningBoltTick(::LightningBolt* bolt) noexcept;
    // Returns true if the packet was handled as a client-side CameraOverhaul command (suppresses server send).
    bool onSendToServerPacket(::Packet const& packet) noexcept;

    // Config helpers used by UI and commands.
    co::ConfigData getConfigSnapshot() const noexcept;
    void           applyConfigAndSave(co::ConfigData const& cfg, bool resetIntegrators) noexcept;
    bool           reloadConfigFromDisk(bool logChanges = true) noexcept;
    int            openMenuKeyCode() const noexcept { return mOpenMenuKeyCode.load(std::memory_order_relaxed); }

private:
    CameraOverhaulMod() = default;

    void loadAndSaveConfig() noexcept;
    void saveConfigIoLocked(co::ConfigData const& cfg) noexcept;
    bool reloadConfigFromDiskIoLocked(bool logChanges, bool onlyIfUnchanged) noexcept;
    void pollConfigHotReload() noexcept;
    void sendLocalChatMessage(std::string const& msg) noexcept;

    double currentAccumulatedTimeLocked() noexcept;
    double stepClockLocked(std::chrono::steady_clock::time_point now, double& outDeltaTime) noexcept;
    void   resetWorldStateLocked() noexcept;

    std::weak_ptr<ll::mod::NativeMod> mSelfWeak{};

    std::atomic<bool>    mLoaded{false};
    std::atomic<bool>    mShutdown{true};
    std::atomic<int>     mOpenMenuKeyCode{0};
    std::atomic<bool>    mAutoReloadConfig{true};
    std::atomic<int64_t> mLastHotReloadCheckMs{0};
    std::atomic<int>     mPendingSaves{0};

    // Lock ordering: mConfigIoMutex -> mStateMutex (never acquire mConfigIoMutex while holding mStateMutex).
    mutable std::mutex mStateMutex{};
    co::ConfigData     mConfig{};
    uint64_t           mConfigGeneration = 0;
    co::CameraSystem   mCameraSystem{};
    co::ScreenShakes   mScreenShakes{};

    // Monotonic TimeSystem state (matching upstream TimeSystem.java).
    bool                                  mClockInit = false;
    std::chrono::steady_clock::time_point mPrevTime{};
    double                                mAccumulatedTime = 0.0;

    // Frame / world tracking to avoid double-stepping within the same rendered frame
    // and to reset integrators cleanly across world exits or dimension swaps.
    ::LocalPlayer const*         mLastPlayer   = nullptr;
    ::LevelRendererPlayer const* mLastRenderer = nullptr;
    uint32_t                     mLastFrameId  = 0;
    bool                         mHasLastFrame = false;
    co::Vec3d                    mLastAppliedOffset{}; // (dPitch, dYaw, dRoll) in deg

    // Hand swing reusable shake handle (matching LocalPlayerMixin.java).
    uint64_t mHandSwingShakeHandle = 0;

    // Track LightningBolt instances that already triggered their strike shake (timestamped to avoid ABA & mass-clear).
    std::unordered_map<uintptr_t, std::chrono::steady_clock::time_point> mSeenLightningBolts{};

    std::mutex                        mConfigIoMutex{};
    std::filesystem::path             mConfigPath{};
    bool                              mHasConfigWriteTime = false;
    bool                              mSyncWriteTimeOnly  = false;
    std::filesystem::file_time_type   mLastConfigWriteTime{};

    SettingsUi mSettingsUi{};
};

} // namespace comod
