# Cam Subject Tracker

A native Windows x64 virtual camera for OBS. This build delivers the first two milestones of the [engineering plan](Cam_Subject_Tracker_Build_Plan.md): a C++20/Qt Quick desktop app and a registered DirectShow output with a moving 1080p30 test pattern. The filter supplies standby frames when the publisher closes or crashes and resumes live output on the same OBS source when the publisher returns.

## Try the camera

1. Install **Cam Subject Tracker Setup.msi** and start **Cam Subject Tracker** from the Start menu.
2. Select **Start test pattern**. Check the moving marker at the bottom of the color bars.
3. In OBS, choose **Sources → + → Video Capture Device**. Select **Cam Subject Tracker Camera** and leave the resolution set to **Device Default**.
4. Stop and restart the pattern. OBS should show the standby marks between live frames. The monitor, camera output and fallback operate locally. Audio uses a separate OBS source.

The current input is synthetic. The deployment target is Windows 11 x64. Windows 10 compatibility remains unverified. Sony/USB capture, unplug/replug recovery, AI subject selection and automatic framing follow the Windows 11 OBS acceptance gate.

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
| `CamSubjectCamera.dll` | x64 DirectShow camera consumed by OBS |
| `test_frame_producer.exe` | Standalone moving-pattern publisher, Ctrl+C to stop |
| `virtual_cam_probe.exe` | Device discovery, format, sample delivery and restart checks |

For an uninstalled development run, add `.build-tools/Qt/6.5.3/msvc2019_64/bin` to PATH and launch `out/build/bin/cam_tracker.exe`. Use the MSI for registration. Build results, test results and release gates are in [validation status](docs/validation-status.md). The [OBS and installer procedure](docs/obs-validation.md) covers acceptance, troubleshooting and rollback. See the [IPC and format contract](docs/virtual-camera.md) and [third-party notices](NOTICE.md).
