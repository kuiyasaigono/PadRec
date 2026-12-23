# PadRec for Wii U

Record the **Wii U GamePad screen and optional stereo audio** straight to an SD card with [Aroma](https://aroma.foryour.cafe/). No capture card, PC or network connection is needed while recording.

[日本語](#日本語) · [English guide](README_EN.txt) · [日本語ガイド](README_JA.txt) · [Build instructions](BUILD.txt)

## Why I made PadRec

There were already ways to record the Wii U GamePad, but some of the tools I found only ran on Linux. Others took more setup than I wanted for a quick recording. I made PadRec so I could press a few buttons on the GamePad and save a video straight to the SD card.

> **v0.11.0 is experimental.** It has passed PC simulations, but this version has not been tested on a Wii U. Back up your SD card and save your game before trying it.

## Make a first recording

1. Use a FAT32 SD card with a standard Aroma Beta-26 or later setup. Under **Releases**, download **`PadRec-v0.11.0-Aroma.zip`**. The automatic *Source code* archives do not contain the plugin.
2. Power off your Wii U. On the SD card, move any existing `PadRec*.wps` and `PadLink*.wps` out of the plugins folder. Keep the old files as backups.
3. Extract the ZIP and copy only `wiiu/environments/aroma/plugins/PadRec.wps` to **`SD:/wiiu/environments/aroma/plugins/PadRec.wps`**. Safely eject the card and put it back in your console.
4. Start at the Wii U Menu icon screen. On GamePad 1, hold **R + ZL** and tap **Plus (+)**. Look for `REC + audio` or `REC (silent)`.
5. After 10 seconds, repeat the shortcut. Wait for **`AVI saved`** or `saved (no audio data)` before leaving the app or powering off. Find your video in **`SD:/wiiu/PadRec/`**.

The ZIP also includes an optional unsigned Windows helper with a Japanese interface. [Installation, troubleshooting and recovery](README_EN.txt)

## Controls

Hold **R + ZL** on GamePad 1, then tap one of these buttons.

| Button | Action |
| --- | --- |
| Plus (+) | Start recording or stop and save |
| Minus (−) | Toggle GamePad audio, on by default. Changing it during recording starts a new file. |
| D-pad ↑ | Switch between HQ **854×480** (default) and Lite **512×288** while stopped |
| D-pad ↓ | Cycle recording brightness in games, even during recording. The display stays unchanged. |

**New in v0.11.0** — If a recording looks dark, try **sRGB** or **Soft**. Select **OFF** to keep the original brightness. Splatoon and Mario Kart 8 (Japan, North America and Europe) start with sRGB. Other games start with OFF. Wii U Menu and Mii Maker always use OFF.

## Recording limits

- Motion JPEG AVI targets **10 fps**. Optional audio is 48 kHz, 16-bit stereo PCM from the GamePad output. TV-only sound and microphone input are excluded. A slow card or a busy game can cause repeated frames, gaps or missing audio.
- PadRec starts another file every **10 minutes** with no fixed total time limit. It stops and tries to save if free space falls below about **68 MiB** or cannot be checked. It keeps existing recordings. Try Lite for longer sessions.
- Intended for Wii U games, demos, the Wii U Menu and Mii Maker. The HOME overlay, browser, System Settings and vWii are outside the recording scope. Recording stops when the app leaves the foreground. Start again manually after switching apps.

## 日本語

**PadRec** は、Wii U GamePadの画面と音声をSDカードに直接録画するAroma用プラグインです。録画中はキャプチャーボード、PC、ネット接続が不要です。

### 作ったきっかけ

Wii Uのゲームパッドを録画する方法は前からありました。ただ、自分が見つけたものはLinux専用だったり、ちょっと録りたいだけでも準備に手間がかかったりしました。「ゲームパッドのボタンを押すだけで、そのままSDカードに録画できたらいいのに」と思って作ったのがPadRecです。

> **v0.11.0は試作版です。** PC上で模擬試験を行いました。この版はWii U実機では未確認です。SDカードをバックアップし、ゲームをセーブしてからお試しください。

### 初めて録画する

1. Aroma Beta-26以降の標準構成とFAT32のSDカードを用意します。**Releases** から **`PadRec-v0.11.0-Aroma.zip`** をダウンロードします。自動生成の *Source code* にはプラグイン本体が入っていません。
2. Wii Uの電源を切り、SDカードのpluginsフォルダにある旧版の `PadRec*.wps` と `PadLink*.wps` をフォルダの外に退避します。
3. ZIPを展開し、`wiiu/environments/aroma/plugins/PadRec.wps` だけを **`SD:/wiiu/environments/aroma/plugins/PadRec.wps`** にコピーします。SDカードを安全に取り外して本体に戻します。
4. Wii Uメニューのアイコンが並ぶ画面で、GamePad 1の **RとZLを押しながら＋** を押します。`REC + audio` または `REC (silent)` が出たら録画中です。
5. 10秒ほどで同じ操作を繰り返し、**`AVI saved`** または `saved (no audio data)` が出てから画面を切り替えるか、電源を切ります。保存先は **`SD:/wiiu/PadRec/`** です。

付属のWindows用導入ツールは任意です。署名はありません。[導入・トラブル対処・復旧の詳しい手順](README_JA.txt)

### 操作方法

GamePad 1で **RとZLを押したまま**、次のボタンを1回押します。

| ボタン | 操作 |
| --- | --- |
| ＋ | 録画を開始、または停止して保存 |
| − | GamePad音声のオン・オフ。初期設定はオン。録画中に変えると別ファイルに切り替え |
| 十字キー ↑ | 停止中にHQ **854×480**（初期設定）とLite **512×288** を切り替え |
| 十字キー ↓ | ゲームの録画映像だけ明るさを変更。録画中も変更可能 |

**v0.11.0の新機能**　録画が暗いときに、補正を **sRGB → Soft（弱め）→ OFF（補正なし）** の順に切り替えられます。スプラトゥーンとマリオカート8の日本・北米・欧州版はsRGB、それ以外のゲームはOFFで始まります。Wii UメニューとMiiスタジオは常にOFFです。

### 録画の仕様と制限

- Motion JPEG形式のAVIで、目標は **10fps** です。音声はGamePad向けの48kHz・16bit・ステレオPCMです。テレビだけに出る音とマイク音声は対象外です。ゲームやSDの負荷によってはコマや音が抜ける場合があります。
- **10分ごとに自動分割** して録画を続けます。合計時間の設定上限はありません。SDの空きが **約68 MiB** を下回るか、空きを確認できなくなると、保存を試みて停止します。過去の録画は削除しません。長時間録画にはLiteがおすすめです。
- 対象はWii Uのゲーム、体験版、Wii Uメニュー、Miiスタジオです。HOMEボタンで開く画面、ブラウザー、本体設定、vWiiは対象外です。別のアプリへ移ると停止するため、移動先でもう一度録画を開始してください。

## Project

[Build and references](BUILD.txt) · [PC test report in Japanese](TESTS_JA.txt) · [GPL-3.0-or-later](LICENSE)

Thanks to the developers of [ScreenshotWUPS](https://github.com/wiiu-env/ScreenshotWUPS), [WiiUPluginSystem](https://github.com/wiiu-env/WiiUPluginSystem) and [wut](https://github.com/devkitPro/wut). PadRec is an independent homebrew project and is not affiliated with Nintendo.
