# PadRec for Wii U

Record the **Wii U GamePad screen and optional stereo audio** straight to your SD card with [Aroma](https://aroma.foryour.cafe/). No PC, network connection or capture card is needed while recording.

[日本語](#日本語) · [Releases](https://github.com/kuiyasaigono/PadRec/releases) · [English guide](Source/README_EN.txt) · [日本語ガイド](Source/README_JA.txt)

**[Download PadRec-v0.12.0-Aroma.zip / 導入用ZIP](https://github.com/kuiyasaigono/PadRec/releases/download/v0.12.0/PadRec-v0.12.0-Aroma.zip)** · [Release notes / 更新内容](https://github.com/kuiyasaigono/PadRec/releases/tag/v0.12.0)

Start recording on the Wii U Menu, then launch a game. **v0.12.0** saves the first clip and resumes in a new AVI when the next supported GamePad screen appears. Look for `REC` again. The transition and the HOME overlay are skipped.

**v0.12.0** では、Wii Uメニューで録画を始めてからゲームを起動すると、次の対応画面で別のAVIに自動再開します。メニューに戻ったときも同じです。切り替え中やHOMEボタンの画面は録れません。移動先で `REC` が出たことを確認してください。

## GamePad recordings / 実機録画

I used PadRec to capture the GamePad screen and stereo audio on my Wii U at **854 × 480, 10 fps**. I trimmed the first two clips and converted all three from AVI to MP4 for playback here.

Wii U実機で、ゲームパッドの画面とステレオ音声をPadRecで録画しました（**854×480・10fps**）。最初の2本は一部をカットし、3本ともここで再生できるようにAVIからMP4に変換しました。

### Wii U Menu / Wii Uメニュー

https://github.com/user-attachments/assets/fc066614-ef01-40e7-ba7f-1e8ccf914d73

### Splatoon – GamePad map / スプラトゥーンのマップ

https://github.com/user-attachments/assets/dddd957e-d566-4c85-a446-3514e921ba72

### Splatoon – Squid Jump / スプラトゥーンのイカジャンプ

https://github.com/user-attachments/assets/3748e03d-8869-4a02-aa86-be2d218e5abe

## Why I made PadRec

There were already ways to record the GamePad, but some tools I found only ran on Linux. Others took a lot of setup just to save a short clip. I made PadRec so I could press a few buttons on the GamePad and start recording right away.

## Getting started

**v0.12.0 has been tested on Wii U hardware.** Results may vary by game and setup. Use at your own risk. Back up your SD card and save your game first.

1. Use a FAT32 SD card with Aroma Beta-26 or later. Download the **Aroma ZIP** linked above. The source archives do not include the installable plugin.
2. Turn off your Wii U. Move any old PadRec or PadLink plugins out of the plugins folder. Extract the ZIP and copy only `PadRec.wps` to `SD:/wiiu/environments/aroma/plugins/`.
3. Try a 10-second clip on the Wii U Menu. Hold **R + ZL** on GamePad 1 and tap **Plus** to start. Repeat to stop. Wait for the save confirmation before powering off.

## Controls / 操作方法

Hold **R + ZL** and tap one button.　**RとZLを押したまま**、次のボタンを1回押します。

| Button | Action | 操作 |
| --- | --- | --- |
| ＋ | Start or stop recording | 録画開始・停止して保存 |
| − | Toggle GamePad audio (on by default) | 音声オン・オフ（初期設定はオン） |
| ↑ | Switch HQ 854×480 / Lite 512×288 while stopped | 停止中にHQとLiteを切り替え |
| ↓ | Cycle recording brightness in games | ゲームの録画映像の明るさを切り替え |

Videos are saved to **`SD:/wiiu/PadRec/`** as Motion JPEG AVI at a target of 10 fps. PadRec starts a new file every 10 minutes and tries to save and stop if free space drops below about 68 MiB or can't be checked. Audio and HQ/Lite carry over to the next supported title. Each game uses its own brightness preset. The same shortcut stops recording or cancels a pending restart. Stop before opening a private screen. Changing audio during recording starts a new file.

If the recording looks dark, try **sRGB** or **Soft**, or select **OFF** for the original brightness. This only affects recorded video. Splatoon and Mario Kart 8 (Japan, North America and Europe) start with sRGB. The Wii U Menu and Mii Maker always use OFF.

## 日本語

PadRecは、Wii Uゲームパッドの画面と音声をSDカードに直接録画できるAroma用プラグインです。録画中はPCもネット接続もキャプチャーボードもいりません。

### 作ったきっかけ

ゲームパッドを録画する方法は前からありました。ただ、自分が見つけたものはLinux専用だったり、ちょっと録りたいだけでも準備に手間がかかったりしました。「ゲームパッドのボタンを押すだけで、すぐに録画できたらいいのに」と思って作ったのがPadRecです。

### 導入と録画

**v0.12.0はWii U実機で動作を確認しました。** ソフトや環境によって動作が異なる場合があります。ご利用は自己責任でお願いします。SDカードをバックアップし、ゲームをセーブしてからお試しください。

1. Aroma Beta-26以降の標準構成とFAT32のSDカードを用意します。ページ上部の**導入用ZIP**をダウンロードしてください。
2. Wii Uの電源を切り、旧版のPadRecとPadLinkをpluginsフォルダの外へ退避します。ZIPを展開し、`PadRec.wps` だけを `SD:/wiiu/environments/aroma/plugins/` にコピーします。
3. Wii Uメニューで **RとZLを押しながら＋** で録画開始。10秒ほどで同じ操作をして停止し、保存完了の通知を待ちます。保存先は **`SD:/wiiu/PadRec/`** です。

目標10fpsのMotion JPEG形式のAVIで、10分ごとに自動分割して録画を続けます。空きが約68 MiBを下回るか、空きを確認できなくなると、保存を試みて停止します。自動再開時は音声と画質を引き継ぎ、明るさはソフト別の初期設定になります。再開待ちも **R＋ZL＋プラス** で取り消せます。映したくない画面を開く前には手動で止めてください。録画中に音声を切り替えると別ファイルになります。

録画が暗いときは、ゲーム中に **R＋ZL＋十字キー下** で **sRGB → Soft（弱め）→ OFF（補正なし）** と切り替えられます。手元の画面の明るさは変わりません。スプラトゥーンとマリオカート8の日本・北米・欧州版はsRGBで始まり、Wii UメニューとMiiスタジオは常に補正なしです。

## Source and license

[Source code](Source/) · [Build instructions and credits](Source/BUILD.txt) · [PC test report in Japanese](Source/TESTS_JA.txt) · [GPL-3.0-or-later](Source/LICENSE)

Run the build commands from the `Source` directory. PadRec is an independent homebrew project and is not affiliated with Nintendo.
