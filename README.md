# Cam Subject Tracker

Cam Subject Tracker follows a person in a webcam or capture-card feed and sends the reframed video to streaming and production apps at **1080p30**. It runs on Windows x64 and exposes **Cam Subject Tracker Camera** as a DirectShow capture device.

You can switch between connected cameras. The app tracks and outputs **one camera at a time**. It remembers the selected camera, retries after device loss, and holds the last good picture through short gaps. For longer gaps, the output goes to standby.

Cam Subject Tracker is free to use. Its source code is available under the [MIT License](LICENSE).

## Try the camera

1. Install the Windows x64 MSI from [GitHub Releases](https://github.com/mel0620/cam-subject-tracker/releases) or [build it locally](#build-and-package). Start **Cam Subject Tracker** from the Start menu.
2. Select **Choose camera** and pick your capture card or webcam in **Input**. Leave **Automatic format** selected initially. The output monitor shows the live image. To check the output with color bars, stop the camera and select **Start test pattern** in the preview or the **⋯** menu.
3. In your streaming app, add **Cam Subject Tracker Camera** as a video input. Use the default format or select **1920 × 1080 at 30 fps**.
4. With **Auto reconnect** enabled, unplug and reattach the selected camera. The same virtual camera source should show standby, then return to live video. Use **Reconnect** to force a fresh session. **Stop** cancels retries.

The badge shows **Output connected** when an app is pulling live video, **Output on standby** when an app is pulling standby frames, and **Output disconnected** when no app is pulling frames.

The preview border repeats this state. It uses the theme's accent color while an app is pulling live video and the warning color while an app is pulling standby frames.

- **OBS Studio** — Open **Sources → + → Video Capture Device** and select **Cam Subject Tracker Camera**.
- **vMix** — Open **Add Input → Camera** and look for **Cam Subject Tracker Camera** in the device list. [vMix camera input guide](https://www.vmix.com/help29/Capture.html)

### App updates

The app checks for published GitHub releases at startup and periodically while open. You can also choose **Check for updates…** in the **⋯** menu. Choose **Download update**, close the apps using the virtual camera, then choose **Install update** to start Windows Installer. If the updater in 0.5.5 or 0.5.6 reports that Windows cannot open the MSI, close the tracker and any streaming apps and install the newer MSI manually once.

### Camera audio

Add your physical camera microphone or HDMI capture-card audio as a separate input in your streaming app. **Streaming setup → Camera audio** shows the Windows input name when it can match it to your camera. Confirm that the input's audio meter moves.

### Subject tracking

With **Auto track** enabled, the app follows a single detected person. It can detect someone facing away as long as their body remains visible. For a group shot, choose **Select subject** and click the numbered box around the person you want to follow. **Subject locked** confirms the selection. The picker shows the full source frame while the virtual camera keeps its current shot. Choose **Change subject** to select someone else or **Unlock subject** to return to automatic selection. During a brief obstruction, the app holds the shot. After a longer loss it eases wide and keeps looking for the locked person during the current camera session. Preview boxes stay in the app.

The app remembers how the person you follow looks from several angles, so it can tell people apart when they cross and find your subject again after they leave and return. It compares overall appearance, not faces. If it is unsure, it stays wide instead of guessing. With **Auto track** and no lock, it switches to a new person when they are alone in view for several seconds and clearly someone else. This appearance data stays in memory, is never saved to disk, and is cleared when you close the app. People dressed alike, such as a robed choir, are harder to tell apart, so lock your subject before they join a group.

**Threshold Medium** holds a steady shot through small motions and brief gestures. Use **Threshold High** for a steadier podium shot or **Threshold Low** when you want the camera to follow smaller changes in position. Panning waits for sustained subject movement, and zooming waits longer for a sustained change in apparent subject height.

Turn on **Tracking options → Center subject** to place the tracked person in the middle of the output shot as space in the source image allows. The app still waits for sustained movement before reframing. This setting is saved for your next session.

Turning off **Auto track** eases the current framing back to a full wide shot.

Open **Input → Video quality…** to adjust brightness, contrast, saturation, warmth, noise reduction, and sharpness. The changes apply to the preview and the virtual camera output. Turn off **Apply adjustments** to bypass the controls or use **Reset** to return them to neutral. Adjustments are saved with the current setup and any service profile you save.

Open **⋯ → Theme** to choose **Slate Dark**, **Midnight**, **Light**, or **Warm Light**. Your choice is saved between sessions.

### Live production controls

- **Tracking options → Stage zone** opens the full input locally. Use **Edit zone** and drag around the area you want to track. Press **Esc** or **Cancel** to leave without changing it. **Clear** appears once a zone is set and restores full-frame detection.
- **Hold shot** freezes the crop while the camera continues delivering live video. Choose **Resume tracking** or **Auto** to return control to the tracker.
- **Wide Stage**, **Pulpit**, and **Center Stage** recall saved crops. The shot bar highlights the one in use. **Save preset…** replaces a slot with the current shot. In the app, use **Ctrl+1**, **Ctrl+2**, or **Ctrl+3** for presets, **Ctrl+H** to hold, and **Ctrl+R** to resume. **Profiles & shortcuts** lists these keys. Turn on **Use shortcuts in other apps** there for the corresponding **Ctrl+Alt** shortcuts while another app has focus.
- **Profiles & shortcuts → Service profile** restores a saved camera, format, tracking options, stage zone, shot presets, and video quality adjustments. **Save profile…** creates a new profile or updates one with the same name.
- After the same camera reconnects, the app resumes a manual subject lock only after a confident match. The reference lasts for the current app session. **Stop**, **Unlock subject**, and switching cameras clear it.
- **Streaming setup → Check audio sync…** compares the visible clap time with the audio peak in a recording. The app can find the peak in a Windows-readable MP4 or MOV. For other formats, enter both timestamps manually. Apply the calculated offset in your streaming app.

The virtual camera has been tested on Windows 11 x64 with OBS Studio and a generic DirectShow capture graph. vMix, Windows 10, the Sony HDMI capture setup, and hardware-specific HDMI signal-loss behavior remain unverified. See the [validation results](docs/validation-status.md).

## Build and package

Build on Windows x64 with Visual Studio 2019 16.11 or 2022, the x64 C++ desktop workload, Windows SDK, CMake and Ninja, Git, Python 3.12+, and the .NET 8 SDK.

```powershell
git clone https://github.com/mel0620/cam-subject-tracker.git
cd cam-subject-tracker
./scripts/bootstrap.ps1
./build.cmd
./scripts/package.ps1
```

Bootstrap downloads the pinned dependencies to `.build-tools/`. The build command configures the CMake preset, compiles and runs CTest. Packaging stages the native binaries, Qt plugins and QML, MSVC runtime and license texts, launches the staged app for a smoke test and produces `out/Cam Subject Tracker Setup.msi`. The initial build downloads dependencies. Installed programs work offline.

| Build output | Purpose |
|---|---|
| `cam_tracker.exe` | Desktop output monitor and start/stop control |
| `camera_input.exe` | Media Foundation enumeration, format negotiation and capture worker |
| `CamSubjectCamera.dll` | x64 DirectShow virtual camera |
| `test_frame_producer.exe` | Standalone moving-pattern publisher, Ctrl+C to stop |
| `virtual_cam_probe.exe` | Device discovery, format, sample delivery and restart checks |

For a development run, add `.build-tools/Qt/6.5.3/msvc2019_64/bin` to PATH and launch `out/build/bin/cam_tracker.exe`. Install the MSI to register the camera with Windows.

### Prepare a release

Set the product version in `CMakeLists.txt` and push a matching tag such as `v0.5.4`. After the Windows build and installer lifecycle tests pass, GitHub Actions creates a draft release with the standalone MSI and its SHA-256 checksum. See the [public release checklist](docs/validation-status.md#release-gate).

## Project documentation

- [Virtual camera and frame format](docs/virtual-camera.md)
- [OBS validation, troubleshooting, and installer rollback](docs/obs-validation.md)
- [License](LICENSE) and [third-party notices](NOTICE.md)

## Support development

Donations are optional. Use **Donate…** in the app for Maya, GCash, and MariBank QR codes, or support the project through [Buy Me a Coffee](https://buymeacoffee.com/rommelcuneta).
