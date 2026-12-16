# Windows camera acceptance

Record the Windows build, OBS version, MSI version, hardware and test duration for each run. Use a separate OBS scene collection on a test machine.

## Installer and desktop

1. Install the x64 MSI. Approve the Windows Installer elevation request. Open **Cam Subject Tracker** from Start.
2. Confirm the monitor shows **Standby** and the badge reads **Output disconnected**. Select **Start test pattern**. Check that the marker travels across the bottom of the color bars.
3. In x64 OBS add **Sources → Video Capture Device → Create new**. Select **Cam Subject Tracker Camera** with **Device Default**. Verify the marker moves and its orientation matches the app. The camera has one mode, RGB32, 1920 × 1080 at 30 fps. The output is video-only.
4. Record a short clip. Stop the pattern, wait for the dark standby frame with three marks, then restart the pattern. Keep the same OBS source throughout. Close and reopen the desktop application and repeat. Play back the recording to check both transitions.
5. Leave the pattern running for 30 minutes, then restart OBS. Record any missing samples, stalls or OBS source reconfiguration. Repeat on both Windows 10 and Windows 11.

## Automated checks

Run from the repository root in a normal x64 Windows logon session.

```powershell
./build.cmd
& 'C:/Program Files/Cam Subject Tracker/virtual_cam_probe.exe' --registered
python tests/obs_capture.py --seconds 1800
python tests/obs_desktop_recording.py
```

`virtual_cam_probe --self-test` loads the adjacent COM DLL directly and uses a unique IPC channel. Its capture graph checks media negotiation, sample size and timestamps, kills its own test publisher and checks fallback and restart. `--registered` instead enumerates the Windows capture category, binds the matching moniker and reads real samples. `--absent` checks removal.

The optional Python checks use the installed OBS 33.x libraries or a self-contained copy of its desktop application. FFmpeg is required for the desktop recording check. Both use synthetic frames in a separate channel. The desktop test creates its own portable scene, profile, log and MKV under `out/obs-desktop-*`. It requires an interactive Windows login. For testing an uninstalled build, add `--temporary-registration` to the capture-module test. This creates temporary per-user camera keys and removes them when it finishes. The desktop recording test requires an existing registration or can run while that temporary registration is active. Both scripts accept `--bin` and `--obs` for alternate build and OBS paths.

## Physical-input checks

Use the build's Qt SDK bin directory on PATH for these development probes. Select the exact device name reported by the Media Foundation helper. The probes use a temporary channel and leave saved camera preferences untouched.

```powershell
./out/build/bin/camera_input.exe --list
./out/build/bin/camera_recovery_probe.exe --kill-worker OsmoPocket4
./out/build/bin/camera_recovery_probe.exe --usb-cycle OsmoPocket4
python tests/obs_capture.py --physical-name OsmoPocket4
```

For the USB cycle, wait for READY, unplug the USB cable, wait for LOSS and reconnect the same device. The probe checks the device identity and waits for fresh frames with a new producer epoch. The OBS check samples pixels in memory without saving physical camera footage. An HDMI-disconnect test requires the HDMI capture card and camera used at the venue.

## Flicker and device refresh

Use the build's Qt SDK bin directory on PATH. The OBS test uses a synthetic source and verifies that the candidate DLL is loaded inside the test process. It forces brief frame-buffer stalls and checks that no standby frames appear during live playback. It also checks that standby appears after the producer stops and that video returns on the same source after restart.

```powershell
./out/build/bin/camera_recovery_probe.exe --check-refresh
python tests/obs_capture.py --check-flicker --seconds 12
```

The refresh probe checks that an incomplete device scan keeps the same worker and frame stream. The OBS probe uses an existing DirectShow registration for discovery. Use `--temporary-registration` when no camera is registered.

Add `--check-obs-status` to verify that the OBS connection status follows the capture source. The test checks the status before opening the source, while OBS receives standby and live samples, and after closing the source with the video publisher still running.

## Camera audio

Add an **Audio Input Capture** source in the same scene as **Cam Subject Tracker Camera** and choose the camera microphone or HDMI capture-card audio. The app shows the matching Windows input when available. If the entry is missing, check **Windows Settings → System → Sound → Input** for the device. With an HDMI card, also check that the camera sends audio over HDMI.

The optional smoke test opens only the audio device named on the command line and reports the audio sample count and peak level. It saves no recording. Use `camera_input.exe --list-audio` to find the exact input name. Combine the audio and physical video flags to verify the actual device pair, or omit the physical-video flag to use the virtual camera's synthetic pattern.

```powershell
python tests/obs_capture.py --audio-name 'Microphone Array (Realtek(R) Audio)' --seconds 5
```

## Installer lifecycle and rollback procedure

On a clean elevated Windows x64 test machine, run `./tests/installer-lifecycle.ps1`. It checks install, repair, registered streaming after each operation and uninstall. The script refuses to replace an existing camera and saves verbose MSI logs beside the package. The Windows CI job runs it after packaging.

For an operator rollback, close the tracker and OBS so the filter DLL can be unloaded. Use **Settings → Apps → Cam Subject Tracker → Uninstall**. Run the build copy of `virtual_cam_probe --absent` to verify removal. Install the previous known-good MSI and reopen OBS. Compatible releases must retain the CLSID and friendly name. Application diagnostics remain in the per-user application data directory.

## Troubleshooting

| Symptom | Check |
|---|---|
| Camera missing from OBS | Use x64 OBS, install or repair the MSI, then run the installed probe with `--registered`. Restart OBS if it cached the list. |
| Standby in OBS | Start the pattern in the desktop application. Run producer and OBS in the same Windows logon session. |
| Publisher already running | Stop the independent `test_frame_producer.exe` you started or use that publisher. One process owns the program channel. |
| Permission or IPC error | Run the app normally in your interactive logon. The local shared-memory ACL grants access to that logon SID. |
| Desktop cannot start | Repair the MSI. Development builds require the pinned Qt SDK's `bin` directory on PATH. |
| Need diagnostics | Inspect `%LOCALAPPDATA%/Cam Subject Tracker/events.jsonl` and the OBS log. The app rotates its event log at 1 MiB. |
