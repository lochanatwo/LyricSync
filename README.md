# LiveLyrics

LiveLyrics is a live chord and lyrics display with two ways to run it: a VST3 effect that follows your DAW transport, and a standalone desktop app for manual performance control. Either version can host a lyric-only phone and browser view over your local network. The embedded server supports up to eight connected screens.

## Choose a version

### DAW plugin (VST3)

Insert **LiveLyrics** on a stereo track in your DAW. The plugin passes audio through unchanged and follows the host playhead. Time-coded lyrics follow the DAW timeline. For lyrics without timestamps, one chord-and-lyric row advances per measure using the DAW's PPQ position and time signature. Tempo, meter and lyric position are sent to every connected viewer; while the host transport is available, screen scroll controls follow the DAW.

### Standalone app

Launch LiveLyrics without a DAW. Use the on-screen arrows or laptop arrow keys to scroll, or use the standalone Auto scroll speed and Tap tempo controls. Everyone connected can still change the shared scroll position. Each viewer's zoom and key transpose stay local to that device.

## Features

- Dark, high-contrast chord sheet with 15 visible chord-and-lyric rows by default. Desktop and phone viewers have their own zoom controls; changing zoom never changes the shared scroll position.
- Smooth lyric movement, universal shared scrolling, and a large performance view.
- Per-screen transpose to all 12 chromatic keys, with the signed `TRANSPOSED BY: N` amount shown. Add a `Key- A#` line, `Key- A# | TRANSPOSED BY: 0`, or include a key in the title such as `Key-D`.
- Song search by title and lyrics. In the desktop performance view, press **Ctrl+F** on Windows or **Command+F** on macOS to search song names.
- Eight band roles, remote device list, connection QR code, local Wi-Fi browser view, and per-device sync nudge.
- Blank rows are preserved exactly, so spacing in imported lyric sheets remains visible. Zoom is a display-wide setting on each screen and stays consistent as you change songs.
- On iPhone, add the viewer page to the Home Screen for Apple's fullscreen display. Android supports fullscreen in the browser. Desktop, iPhone and Android viewers keep their display preferences on that device.
- The audio callback only reads the host playhead and publishes lock-free scalar atomics. It does not lock the lyrics model or perform network work.

For chords, place a chord-only line immediately above its lyric line:

```text
Key- A#
[CHORUS]
A                         E
Ratakin ehaa agilee, thaniwenna bea
                         A
Sithakin nowe kisida, haravanne maa
```

## Download from GitHub Actions

1. Create a GitHub repository and upload the unzipped project files, including `.github/workflows/build.yml`.
2. Open **Actions**, choose **Build LiveLyrics**, and select **Run workflow**. Every push also starts a build.
3. Download the artifact for your OS and version:
   - `LiveLyrics-Standalone-Windows` or `LiveLyrics-Standalone-macOS-universal`
   - `LiveLyrics-DAW-VST3-Windows` or `LiveLyrics-DAW-VST3-macOS-universal`
4. Unzip the artifact. Run `LiveLyrics.exe` or `LiveLyrics.app` for standalone. To install VST3, copy `LiveLyrics.vst3` to `C:\Program Files\Common Files\VST3\` on Windows or `/Library/Audio/Plug-Ins/VST3/` on macOS, then rescan plug-ins in your DAW.
5. If macOS blocks the app or plug-in, run `xattr -dr com.apple.quarantine /path/to/LiveLyrics.app` or `xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/LiveLyrics.vst3` in Terminal. Allow LiveLyrics through the firewall on first run. Connect phones to the same Wi-Fi as the computer and scan the QR code shown in LiveLyrics.

If a phone says the link cannot be reached, make sure the phone and computer are on the same Wi-Fi (turn off mobile-data-only mode), select the computer's current Wi-Fi address in the Remote Display panel, and allow LiveLyrics through the Windows/macOS firewall. The QR link is regenerated when the computer changes networks; scan the new code after switching Wi-Fi.

## Build details

GitHub Actions builds Windows with MSVC and macOS as universal arm64 and x86_64. CMake fetches JUCE 9.0.3, CivetWeb and Nayuki QR Code at pinned versions. The workflow checks the browser scripts, runs the LRC parser, live tagger, beat and sync interpolation, and eight-client server tests, and uploads separate standalone and VST3 artifacts for each OS.

If an Actions build fails, paste the failing job log into the LiveLyrics chat and the code can be corrected against the compiler output.
