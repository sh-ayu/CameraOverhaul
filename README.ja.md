# CameraOverhaul (LeviLamina Client 移植版)

[English README (README.md)](README.md)

[**Mirsario/Minecraft-CameraOverhaul**](https://github.com/Mirsario/Minecraft-CameraOverhaul) (**v2.0.5 / Config v3**) を **Minecraft: Bedrock Edition 1.26.60.5 / LeviLamina Client (26.60.x)** 向けにネイティブ C++20 で忠実移植したクライアント Mod です。

横移動（ストレイフ）時のロール傾き、加減速・上下移動によるピッチ傾き、マウス旋回ロール、待機中の揺れ（Camera Sway）、腕振り・爆発・落雷のスクリーンシェイクなど、本家の数式・定数・コンテキスト遷移をそのまま再現しています。エイムやゲームプレイ判定には一切影響しません。

---

## 対応環境

- **Minecraft: Bedrock Edition**: `1.26.60.5` (Windows x64)
- **LeviLamina Client**: `26.60.9`（26.60.x クライアントランタイム）
- **マルチプレイ対応**: 完全クライアントサイド動作。コマンド（`/co`, `/cameraoverhaul`, `.co`, `.cameraoverhaul`）はクライアント側でインターセプトされ、サーバーへは送信されません。

---

## 主な機能

### 本家 v2.0.5 の忠実移植
- **ストレイフ Roll / 速度 Pitch**: 横移動によるロール傾き、前後・上下速度に応じたピッチ傾きを滑らかに適用。
- **旋回 Roll（Turning Roll）**: 水平視点移動に応じたロール傾きと、本家同一の `EaseInOutCubic` カーブによる減衰。
- **待機スウェイ（Camera Sway）**: 停止中に 2D Simplex Noise による自然な揺れをフェードイン／移動時にフェードアウト。
- **カメラスムージング（Camera Smoothing）**: フレームレート非依存の視点補間（見た目のみ。照準・エイム判定には影響しません）。
- **6 種のコンテキストプロファイル**: `walking` / `sprinting` / `swimming` / `flying` / `mounts`（馬など騎乗 Mob） / `vehicles`（トロッコ・ボート）を自動判定し、滑らかに遷移ブレンド。
- **プロシージャル・スクリーンシェイク**:
  - **腕振り**（`LocalPlayer::$swing`）
  - **爆発**（シングル用 `Explosion::explode` + マルチ用 `ClientNetworkHandler::$handle(LevelEventPacket)` のデュアルフック＋重複排除）
  - **落雷・雷鳴**（`LightningBolt::$normalTick`：近距離衝撃 16m/3s + 遠距離雷鳴 192m/7s）
- **視点・ポーズ対応**: 一人称・三人称・逆三人称（`enableInThirdPerson`）に対応し、ゲーム一時停止中は自動停止。

### Bedrock / LeviLamina 向けの追加機能
- **ゲーム内設定 UI パネル**: マウス操作で全項目をリアルタイム調整できるオーバーレイ UI（`General` タブ + 6 コンテキストの `Contexts` タブ、`Shift + クリック` で 5 倍ステップ）。
- **ワンクリックプリセット**:
  - **Upstream Default** — 本家 CameraOverhaul v2.0.5 の初期値へ戻すプリセット。
  - **PvP (No Smooth)** — 全 6 コンテキストの `cameraSmoothing` を `0.0` に設定し、ロール・ピッチ・シェイクを残したまま視点遅延を完全にゼロにするプリセット。
- **クライアントコマンド**: シングル・マルチ問わずチャット欄から操作可能（サーバー送信なし）。
- **任意ホットキー設定**: 初期値は `none`（他 Mod やバニラ操作のキーを奪いません）。UI・コマンド・TOML から好みのキー（`F1`〜`F24`、`A`〜`Z`、`0`〜`9`、`Insert` / `Delete` / `Home` / `End` / `PageUp` / `PageDown`）を割り当て可能。
- **TOML 自動ホットリロード**: `mods/CameraOverhaul/config/cameraoverhaul.toml` をエディタで保存すると約 1 秒以内に自動反映（ゲーム再起動不要）。

---

## 導入方法

### Lip（LeviMC）から導入
```bash
lip install github.com/sh-ayu/CameraOverhaul
```

### 手動導入
1. Minecraft Bedrock `1.26.60.5` 用の **LeviLamina Client**（`26.60.x`）を導入します（LeviLauncher 等）。
2. GitHub Releases から `CameraOverhaul-client-windows-x64.zip` をダウンロードします。
3. 中身の `CameraOverhaul` フォルダをインスタンスの `mods/` 配下へ展開します：
   ```text
   <インスタンス>/mods/CameraOverhaul/
     ├── CameraOverhaul.dll
     ├── manifest.json
     └── LICENSE.md
   ```
4. Minecraft を起動すると、初回起動時に `mods/CameraOverhaul/config/cameraoverhaul.toml` が本家初期値で自動生成されます。

---

## 使い方

### クライアントコマンド
`/` と `.` のどちらのプレフィックスでも使用できます（`/co`, `/cameraoverhaul`, `.co`, `.cameraoverhaul`）。すべてクライアント内で完結し、マルチサーバーには送信されません。

| コマンド | 動作 |
|---|---|
| `/co` または `/cameraoverhaul` | ゲーム内設定 UI パネルを開く |
| `/co ui` / `menu` / `config` / `settings` | ゲーム内設定 UI パネルを開く |
| `/co on` / `/co off` / `/co toggle` | Mod の有効化 / 無効化 / トグル |
| `/co preset default` | 本家デフォルト（Upstream Default）プリセットを適用 |
| `/co preset pvp` | PvP（スムージング無効: 全コンテキスト `cameraSmoothing = 0.0`）プリセットを適用 |
| `/co key <キー名\|none>` | メニュー開閉ホットキーを設定 / 解除（例: `/co key F8`, `/co key none`） |
| `/co reload` | `cameraoverhaul.toml` を手動で即時再読み込み |
| `/co help` | ローカルチャットにコマンド一覧を表示 |

### ゲーム内設定 UI の操作
- `/co` を送信してチャットを閉じるか、設定したホットキーを押すとパネルが開きます。
- 上部の **General** / **Contexts** タブと 6 種のコンテキストボタン（`Walk` / `Sprint` / `Swim` / `Fly` / `Mount` / `Vehicle`）を切り替えて調整できます。
- `-` / `+` ボタンをクリックして数値を変更します（**`Shift` を押しながらクリックすると 5 倍刻み**）。
- **Key: ...** ボタンを押してから任意のキーを押すとホットキーを登録できます（`Backspace` で解除、`Esc` でキャンセル）。
- **`Esc`** キーまたは **Close** ボタンでパネルを閉じ、変更内容は即座に `cameraoverhaul.toml` へ保存されます。

### 設定ファイル（`cameraoverhaul.toml`）
`mods/CameraOverhaul/config/cameraoverhaul.toml`（`configVersion = 3`）に保存されます。本家 Java 版の `cameraoverhaul.toml` と完全互換で、クライアント拡張用の `[client]` セクションを備えています：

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

## ソースからのビルド＆テスト

### 必要環境
- Windows x64、[xmake](https://xmake.io/) 3.0+、LLVM `clang-cl`、Visual Studio Build Tools (MSVC)
- `levilamina` xmake パッケージ（`--ll_sdk=package`）、またはローカル LeviLamina ヘッダ（`--ll_src=<パス>`）＋ `sdk/LeviLamina.lib`（`--ll_sdk=fallback`、既定）

### コア単体テスト（LeviLamina・ゲーム本体不要）
```bat
xmake f -m release --with_mod=n -y
xmake build co_tests
xmake run co_tests
```

### LeviLamina クライアント Mod DLL のビルド
```bat
xmake f -m release --with_mod=y --ll_sdk=fallback -y
xmake build CameraOverhaul
```
ビルド成果物は `bin/CameraOverhaul/` に出力されます。

---

## クレジット＆ライセンス

- **原作 Mod**: [Mirsario/Minecraft-CameraOverhaul](https://github.com/Mirsario/Minecraft-CameraOverhaul)（Mirsario & Contributors、v2.0.5）
- **ライセンス**: 原作と同じく **GNU General Public License v3.0 (GPL-3.0)** の下で公開されます。詳細は [LICENSE.md](LICENSE.md) をご覧ください。
