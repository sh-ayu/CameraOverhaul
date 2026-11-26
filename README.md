# CameraOverhaul (LeviLamina Client Port)

[日本語版 README はこちら (README.ja.md)](README.ja.md)

A faithful native C++20 port of [**Mirsario/Minecraft-CameraOverhaul**](https://github.com/Mirsario/Minecraft-CameraOverhaul) (**v2.0.5 / Config v3**) for **Minecraft: Bedrock Edition 1.26.60.5** with **LeviLamina Client (26.60.x)**.

CameraOverhaul enhances immersion and movement feedback by subtly rotating and banking the camera in response to strafing, acceleration, mouse turning, idling, hand swings, explosions, and thunder—without altering your actual aim or gameplay mechanics.

---

## Compatibility

- **Minecraft: Bedrock Edition**: `1.26.60.5` (Windows x64)
- **LeviLamina Client**: `26.60.9` (26.60.x client runtime)
- **Multiplayer**: Fully client-side. Commands (`/co`, `/cameraoverhaul`, `.co`, `.cameraoverhaul`) are intercepted locally and never sent to the server.

---

## Features

### 1:1 Faithful Upstream Core (`v2.0.5`)
- **Strafing Roll & Velocity Pitch**: Smooth camera roll on horizontal strafing and pitch on forward/backward and vertical movement.
- **Turning Roll**: Dynamic roll reaction while panning horizontally, with upstream `EaseInOutCubic` curve and decay smoothing.
- **Idle Camera Sway**: Subtle 2D Simplex noise sway when standing still, with configurable fade-in delay, fade-in length, and fade-out length.
- **Camera Smoothing**: Optional frame-rate-independent pitch/yaw visual smoothing (purely visual; does not affect aim).
- **6 Contextual Profiles**: Automatic smooth blending between `walking`, `sprinting`, `swimming`, `flying`, `mounts` (animals/rideable mobs), and `vehicles` (minecarts/boats).
- **Procedural Screen Shakes**:
  - **Hand Swing** (`LocalPlayer::$swing`)
  - **Explosions** (dual-hooked via `Explosion::explode` for singleplayer + `ClientNetworkHandler::$handle(LevelEventPacket)` for multiplayer, with deduplication)
  - **Lightning & Thunder** (`LightningBolt::$normalTick`: close shockwave + long-range thunder rumble)
- **Perspective & Pause Aware**: Supports First Person, Third Person, and Reverse Third Person (`enableInThirdPerson`), and pauses cleanly when the game is paused.

### Bedrock / LeviLamina Quality-of-Life Additions
- **In-Game Settings UI**: Interactive mouse-driven overlay panel (`General` tab + all 6 `Contexts` tabs) with live adjustments (`Shift + Click` for 5x step).
- **One-Click Presets**:
  - **Upstream Default** — exact defaults from `Mirsario/Minecraft-CameraOverhaul` v2.0.5.
  - **PvP (No Smooth)** — sets `cameraSmoothing = 0.0` across all 6 contexts for instant zero-lag crosshair response while keeping roll, pitch, sway, and shakes.
- **Client-Side Commands**: Control the mod from chat in both singleplayer and multiplayer without touching server commands.
- **Optional Hotkey**: Defaults to `none` (no key stolen by default); bind any key (`F1`–`F24`, `A`–`Z`, `0`–`9`, `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown`) via UI, command, or TOML.
- **Automatic TOML Hot-Reload**: Edits to `mods/CameraOverhaul/config/cameraoverhaul.toml` are detected and applied automatically within ~1 second—no game restart required.

---

## Installation

### Via Lip (LeviMC)
```bash
lip install github.com/sh-ayu/CameraOverhaul
```

### Manual Installation
1. Install **LeviLamina Client** (`26.60.x`) for Minecraft Bedrock `1.26.60.5` (e.g., via LeviLauncher).
2. Download `CameraOverhaul-client-windows-x64.zip` from the GitHub Releases page.
3. Extract the `CameraOverhaul` folder into your instance's `mods/` directory so the layout looks like:
   ```text
   <Instance>/mods/CameraOverhaul/
     ├── CameraOverhaul.dll
     ├── manifest.json
     └── LICENSE.md
   ```
4. Launch Minecraft. On first startup, `mods/CameraOverhaul/config/cameraoverhaul.toml` is generated automatically with upstream defaults.

---

## Usage

### Client Commands
Both `/` and `.` prefixes are supported (`/co`, `/cameraoverhaul`, `.co`, `.cameraoverhaul`). Commands are handled purely on the client and are never transmitted to remote servers.

| Command | Action |
|---|---|
| `/co` or `/cameraoverhaul` | Open the in-game settings panel |
| `/co ui` / `menu` / `config` / `settings` | Open the in-game settings panel |
| `/co on` / `/co off` / `/co toggle` | Enable, disable, or toggle CameraOverhaul |
| `/co preset default` | Apply Upstream Default preset (all settings reset to v2.0.5 defaults) |
| `/co preset pvp` | Apply PvP (No Smooth) preset (`cameraSmoothing = 0.0` on all 6 contexts) |
| `/co key <key\|none>` | Bind or unbind the menu hotkey (e.g. `/co key F8`, `/co key none`) |
| `/co reload` | Immediately reload `cameraoverhaul.toml` from disk |
| `/co help` | Display command help in local chat |

### In-Game Settings UI
- Open with `/co` (close chat to display) or your configured hotkey.
- Switch between **General** and **Contexts** (`Walk`, `Sprint`, `Swim`, `Fly`, `Mount`, `Vehicle`).
- Click `-` / `+` buttons to adjust values (**hold `Shift` while clicking for 5x step**).
- Click **Key: ...** and press a key to bind a hotkey (`Backspace` to unbind, `Esc` to cancel).
- Press **`Esc`** or click **Close** to exit and automatically save to `cameraoverhaul.toml`.

### Configuration (`cameraoverhaul.toml`)
Stored at `mods/CameraOverhaul/config/cameraoverhaul.toml` (`configVersion = 3`). Fully compatible with upstream Java Edition's `cameraoverhaul.toml`, plus an optional `[client]` section:

```toml
[client]
    # Optional hotkey to open the in-game CameraOverhaul settings UI ("none", "F1"-"F24", "A"-"Z", etc.).
    # Default: "none"
    openMenuKey = "none"
    # Automatically hot-reload this file whenever it is modified on disk.
    # Default: true
    autoReloadConfig = true
```

---

## Building from Source

### Prerequisites
- Windows x64, [xmake](https://xmake.io/) 3.0+, LLVM `clang-cl`, Visual Studio Build Tools (MSVC)
- Either the `levilamina` xmake client package (`--ll_sdk=package`) or local LeviLamina headers (`--ll_src=<path>`) + `sdk/LeviLamina.lib` (`--ll_sdk=fallback`, default)

### Standalone Core Unit Tests (no LeviLamina or game required)
```bat
xmake f -m release --with_mod=n -y
xmake build co_tests
xmake run co_tests
```

### Build LeviLamina Client Mod DLL
```bat
xmake f -m release --with_mod=y --ll_sdk=fallback -y
xmake build CameraOverhaul
```
The packaged mod output is generated in `bin/CameraOverhaul/`.

---

## Credits & License

- **Original Mod**: [Mirsario/Minecraft-CameraOverhaul](https://github.com/Mirsario/Minecraft-CameraOverhaul) by **Mirsario & Contributors** (v2.0.5).
- **License**: Released under the **GNU General Public License v3.0 (GPL-3.0)**, matching the upstream project. See [LICENSE.md](LICENSE.md) for the full license text.
