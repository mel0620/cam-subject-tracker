# Cam Subject Tracker

A native Windows x64 virtual camera for OBS. Select a physical camera in the Qt desktop app to publish its video through **Cam Subject Tracker Camera** at 1080p30. The app remembers the selected camera and mode, monitors its capture worker and retries after device loss. Device-list refreshes leave an open stream running. OBS keeps the last good picture through brief gaps and shows standby when that picture is more than one second old. See the [engineering plan](Cam_Subject_Tracker_Build_Plan.md).

## Try the camera

1. Install **Cam Subject Tracker Setup.msi** and start **Cam Subject Tracker** from the Start menu.
2. Select your capture card or webcam in **Select an input camera**. Leave **Automatic format** selected initially. The output monitor shows the live image. To check the output with color bars, stop the camera and select **Start test pattern**.
3. In OBS, choose **Sources → + → Video Capture Device**. Select **Cam Subject Tracker Camera** and leave the resolution set to **Device Default**.
4. With **Auto reconnect** enabled, unplug and reattach the selected camera. OBS should show standby and then live video on the same source. Use **Reconnect** to force a fresh session. **Stop** cancels retries.

The OBS badge turns green when OBS is pulling live video. **OBS · no video** means the source is open and the tracker is on standby. **OBS disconnected** means OBS is no longer pulling frames from the source.

### Camera audio in OBS

Keep **Cam Subject Tracker Camera** as your **Video Capture Device**. In the same OBS scene, add **Sources → + → Audio Input Capture** and select the physical camera microphone or HDMI capture-card audio. The app shows the Windows input name under **OBS audio** when it can match it to your camera. Confirm that the source's meter moves in the OBS Audio Mixer.

If you use the same input in **Settings → Audio**, disable that duplicate entry to avoid echo. If audio leads the picture, record a clap and set the measured difference as a positive **Sync Offset** for the camera audio in **Advanced Audio Properties**. [OBS audio source documentation](https://obsproject.com/kb/audio-sources)

With **Auto track** enabled, the app follows a single detected person. For a group shot, choose **Select subject** and click the numbered box around the person you want to follow. **Subject locked** confirms the selection. The picker shows the full source frame while OBS keeps its current shot. Choose **Change subject** to select someone else or **Unlock subject** to return to automatic selection. During a brief obstruction, the app holds the shot. After a longer loss it eases wide and keeps looking for the locked person during the current camera session. Preview boxes stay in the app. OBS receives the framed video at 1920 × 1080.

**Threshold Medium** holds a steady shot through small motions and brief gestures. Use **Threshold High** for a steadier podium shot or **Threshold Low** when you want the camera to follow smaller changes in position. Panning waits for sustained subject movement, and zooming waits longer for a sustained change in apparent subject height.

Turn on **Center subject** to place the tracked person in the middle of the OBS shot as space in the source image allows. The app still waits for sustained movement before reframing. This setting is saved for your next session.

Turning off **Auto track** eases the current framing back to a full wide shot.

Open **Input → Video quality…** to adjust brightness, contrast, saturation, warmth, noise reduction, and sharpness. The changes appear live in the output preview and in OBS. Turn off **Apply adjustments** to bypass the controls or use **Reset** to return them to neutral. Adjustments are saved with the current setup and any service profile you save.

Use the theme menu at the top of the app to choose **Slate Dark**, **Midnight**, **Light**, or **Warm Light**. Your choice is saved between sessions.

### Live production controls

- **Stage zone** opens the full input locally. Use **Edit zone** and drag around the area you want to track. **Clear** restores full-frame detection.
- **Hold shot** freezes the crop while the camera continues delivering live video. Choose **Resume tracking** to return control to the tracker.
- **Wide Stage**, **Pulpit**, and **Center Stage** recall saved crops. **Save preset…** replaces a slot with the current shot. In the app, use **Ctrl+1**, **Ctrl+2**, or **Ctrl+3** for presets, **Ctrl+H** to hold, and **Ctrl+R** to resume. Turn on **Global shot shortcuts** for the corresponding **Ctrl+Alt** shortcuts while OBS has focus.
- **Service profile** restores a saved camera, format, tracking options, stage zone, shot presets, and video quality adjustments. **Save profile…** creates a new profile or updates one with the same name.
- After the same camera reconnects, the app resumes a manual subject lock only after a confident match. The reference lasts for the current app session. **Stop**, **Unlock subject**, and switching cameras clear it.
- **Check audio sync…** compares the visible clap time with the audio peak in an OBS recording. The app can find the peak in a Windows-readable MP4 or MOV. For other formats, enter both timestamps manually. Apply the calculated offset in OBS Advanced Audio Properties.

The deployment target is Windows 11 x64. Windows 10, the church Sony HDMI chain, and hardware-specific HDMI signal-loss behavior remain unverified.

## Build and package

Use Windows x64, Visual Studio 2019 16.11 or 2022 with the x64 C++ desktop workload, Windows SDK and CMake/Ninja tools, Git, Python 3.12+ and the .NET 8 SDK. Run these commands from the repository root in PowerShell:

```powershell
./scripts/bootstrap.ps1
./build.cmd
./scripts/package.ps1
```

Bootstrap downloads the pinned dependencies to `.build-tools/`. The build command configures the CMake preset, compiles and runs CTest. Packaging stages the native binaries, Qt plugins and QML, MSVC runtime and license texts, launches the staged app for a smoke test and produces `out/Cam Subject Tracker Setup.msi`. The initial build downloads dependencies. Installed programs work offline.

| Build output | Purpose |
|---|---|
| `cam_tracker.exe` | Desktop output monitor and start/stop control |
| `camera_input.exe` | Media Foundation enumeration, format negotiation and capture worker |
| `CamSubjectCamera.dll` | x64 DirectShow camera consumed by OBS |
| `test_frame_producer.exe` | Standalone moving-pattern publisher, Ctrl+C to stop |
| `virtual_cam_probe.exe` | Device discovery, format, sample delivery and restart checks |

For an uninstalled development run, add `.build-tools/Qt/6.5.3/msvc2019_64/bin` to PATH and launch `out/build/bin/cam_tracker.exe`. Use the MSI for registration. Build results, test results and release gates are in [validation status](docs/validation-status.md). The [OBS and installer procedure](docs/obs-validation.md) covers acceptance, troubleshooting and rollback. See the [IPC and format contract](docs/virtual-camera.md) and [third-party notices](NOTICE.md).
