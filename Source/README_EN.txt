PadRec 0.12.0 for Wii U / Aroma

Record the screen and optional audio of GamePad 1 directly to your SD card.
You can record without a PC or Wi-Fi. This experimental version has been
tested on Wii U hardware. Results may vary by game and setup.
Use at your own risk. Save your game before testing.

Why I made PadRec
Some GamePad recording tools I found only ran on Linux. Others took a lot
of setup. I wanted to press a few buttons and record straight to the SD
card whenever I felt like saving a clip.

Use a FAT32 SD card with a standard Aroma Beta-26 or later setup.
Power off the Wii U before removing the card. Back it up on your PC,
then extract PadRec-v0.12.0-Aroma.zip. Choose one installation method.

Manual installation
1. Open SD:/wiiu/environments/aroma/plugins/ on the card.
2. Move all PadRec*.wps and PadLink*.wps files out of that folder.
   Keep them as backups. Even disabled copies can block recording.
3. Copy only wiiu/environments/aroma/plugins/PadRec.wps from the ZIP
   to the same folder on the card. Leave the filename unchanged.

Optional Windows installer (Japanese interface, unsigned)
1. Run PadRecSD.exe from the extracted folder on your PC.
2. Select the Aroma SD card. Check the drive and proposed file moves
   before pressing the install button. Wait for completion.
   The tool moves conflicting files into SD:/wiiu/PadRec_Backup/.

Safely eject the card and put it back in the Wii U before powering on.
Use only one recorder at a time. ScreenshotWUPS is optional and can stay.
To roll back, power off, remove the current plugin from the plugins folder
and restore just one known working version from your backup.

First recording

On the Wii U Menu icon screen, wait about 10 seconds for "PadRec 0.12 ready".
Hold R and ZL together, then tap one button below. Release it between taps.
The game or menu can also respond to these buttons.

  Plus         Start recording or stop and save.
  Minus        Toggle GamePad audio. Changing it while recording starts
               a new file and may cause a brief gap.
  D-pad Up     Switch between HQ 854x480 and Lite 512x288 while stopped.
  D-pad Down   Cycle gamma in games, even while recording in the same file.

Tap Plus with R and ZL held. "starting" means the request was received.
"REC + audio" or "REC (silent)" confirms the first frame was written.
After 10 seconds, repeat the shortcut. Wait for "AVI saved" before switching
apps or powering off. If audio was on but no samples arrived, the message
is "saved (no audio data)". Check the .avi file in SD:/wiiu/PadRec/ on a PC.

If the recording looks dark

Gamma sRGB brightens shadows and midtones. Gamma Soft is gentler.
Each press of the gamma shortcut cycles sRGB -> Soft -> OFF -> sRGB.
It affects only newly recorded frames. The TV and GamePad stay unchanged.
Splatoon and Mario Kart 8 (Japan, North America and Europe) start in sRGB.
Other games start with gamma OFF. Wii U Menu and Mii Maker always use OFF.
A fresh launch without a recording selects HQ and turns audio on.

Recording limits and space

Try Wii U games and demos, Mii Maker or the Wii U Menu icon screen.
The HOME overlay, browser, System Settings and vWii are unsupported.
When the app leaves the foreground, PadRec stops and tries to save.
When the next supported title is ready, PadRec tries to resume into a new
AVI with the same audio and picture settings. Each title starts with its
own brightness preset. Transitions are missing from the video. Start on
the menu and look for REC again after opening a game and after returning.
Stop before viewing private information. R + ZL + Plus also cancels a
pending restart. The request lives only in the loaded plugin. Unloading
it, power-off, detecting an unsupported title or a recording conflict,
recording errors and low space all cancel automatic resume. After about
30 seconds of waiting in the foreground without a new GamePad scan,
PadRec cancels the request and reports "resume timed out". You may start
again by hand. In STATUS.TXT the line "RESUME | GamePad detected" means
the signal returned. Look for REC or a saved AVI to verify capture.

PadRec targets 10 fps with Motion JPEG (4:2:2) in AVI. Audio is 48 kHz,
16-bit stereo PCM from the GamePad output. TV-only sounds and microphone
input are excluded. A missing audio feed may result in silence.
There is no fixed total duration. PadRec starts a new AVI every 10 minutes.
For longer sessions, try Lite. Disabling audio saves about 692 MB per hour.
Video size varies. Record a minute to estimate usage.
Below about 68 MiB free, or if free space cannot be checked, PadRec blocks
new recordings or stops and tries to save the current file. It keeps old
recordings. Free up space before starting again.

Troubleshooting and recovery

No notification? Press L + D-pad Down + Minus to check Aroma for PadRec.
Press X to manage plugins. If disabled, select PadRec, press A to enable it
and Plus to apply. Check SD:/wiiu/PadRec/STATUS.TXT and any .log files.
For display errors, look for the "DRC fmt=" line and the error message.
Heavy load or a slow card can cause repeated frames or gaps. GPU or SD
errors and about 15 seconds without frames can stop a recording.
If the console freezes, discontinue use and remove the plugin after shutdown.

If saving fails, power off and copy the .tmp file to your PC. With Python 3,
open a terminal in Source/ (the repository root for a source checkout).
Replace the example path in this command with the path to your copy.

  python recover.py "path/to/recording.tmp"

The script saves complete frames to a separate .recovered.avi if possible.
It leaves the original file untouched.
