# Changelog

All notable changes to **CameraOverhaul (LeviLamina Client Port)** are documented in this file.

## [Unreleased]

### Fixed

- Config hot-reload keeps the current value of a key whose new value cannot be parsed (for example `turningRollIntensity = 1.5x`) instead of resetting that key to its default, and logs a warning naming the key. Valid edits in the same file still apply, and keys removed from the file still fall back to their defaults.

## [2.0.8] - 2026-12-14

### Fixed

- Fix `lip install`: depend on `github.com/LiteLDev/LeviLamina` with a version range instead of the removed `#client` variant / an exact version. No code changes; the DLL is the same as in v2.0.7.

## [2.0.7] - 2026-11-29

### Fixed

- Saving settings from the settings panel or `/co` commands no longer writes `cameraoverhaul.toml` while holding the camera state lock, so the camera does not stall during the write.
- Config hot-reload no longer replaces a change you just applied with the older file on disk.
- Screen shakes stay well-defined at very large world coordinates or after very long sessions (the simplex noise guards against non-finite and huge inputs).
- The startup log and the settings panel header now show the installed version instead of always showing `v2.0.5`. The version comes from `xmake.lua`, the same value written to `manifest.json`.
- The screen shake lock is taken once per camera update instead of twice.

## [2.0.6] - 2026-11-27

### Changed

- Add a mod icon (`assets/icon.png`) and use it as the package logo on LeviMC Mods instead of the author's avatar. No code changes.

## [2.0.5] - 2026-11-26

Initial public release — faithful native C++20 port of [Mirsario/Minecraft-CameraOverhaul](https://github.com/Mirsario/Minecraft-CameraOverhaul) **v2.0.5 (Config v3)** for **Minecraft: Bedrock Edition 1.26.60.5 / LeviLamina Client 26.60.x**.

### Added
- **Faithful Core Camera System (`src/core/`)**:
  - 1:1 port of upstream `CameraSystem`, `ScreenShakes` (64-slot generational pool), JOML-compatible 2D `SimplexNoise`, `MathUtils`, `Transform`, and `CameraContext`.
  - All 6 contextual profiles (`walking`, `sprinting`, `swimming`, `flying`, `mounts`, `vehicles`) with smooth transition blending and exact upstream default values.
  - Upstream-compatible `cameraoverhaul.toml` (`configVersion = 3`) parser and commented serializer.
- **Bedrock / LeviLamina Integration (`src/mod/`)**:
  - `LevelRendererPlayer::setupCamera` hook with frame-locked pitch/yaw extraction from the live view matrix, position-invariant first-person rotation, and upstream-faithful third-person player-pivot orbit across both back and front views.
  - `LocalPlayer::$swing` hook for subtle hand-swing screen shake and action notification.
  - Dual explosion hooks (`Explosion::explode` for local worlds + `ClientNetworkHandler::$handle(LevelEventPacket)` for remote servers) with deduplication.
  - `LightningBolt::$normalTick` hook for close shockwave and long-range thunder shakes.
- **In-Game Settings UI & Presets**:
  - Mouse-driven HUD overlay panel (`General` + all 6 `Contexts` tabs, `Shift + Click` for 5x step, interactive hotkey binder).
  - Built-in **Upstream Default** and **PvP (No Smooth)** presets.
- **Client-Side Commands & Hot-Reload**:
  - Local-only chat command interception (`/co`, `/cameraoverhaul`, `.co`, `.cameraoverhaul`) via `LoopbackPacketSender::$sendToServer` with local chat feedback.
  - Optional menu hotkey (`[client].openMenuKey`, default `"none"`).
  - Automatic ~1s TOML hot-reload (`[client].autoReloadConfig`, default `true`).
- **Testing & Documentation**:
  - Standalone `co_tests` unit test suite covering math, noise, camera system, screen shakes, view matrix invariance, TOML round-trip, presets, and command/key parsing.
  - Bilingual documentation (`README.md`, `README.ja.md`, `CHANGELOG.md`) and GNU GPL v3.0 `LICENSE.md`.
