# Validation status

Windows 11 validation on 2026-11-26 covers the 0.1.0 virtual-camera foundation and 0.2.0 physical-input build.

| Check | Evidence |
|---|---|
| Native Windows build | MSVC 19.29 x64, Qt 6.5.3, CMake/Ninja Release. The desktop loads its QML and reports the Windows version and display adapter. |
| Native tests | Test-pattern orientation and motion, missing/stale frames, single-producer ownership, fixed frame size, latest-slot selection, producer epoch replacement, QML startup, desktop button start/stop and cross-process graph recovery. |
| DirectShow graph | A real capture graph negotiates RGB32 at 1920 × 1080 and 30 fps, checks sample timestamps/lengths, force-terminates the publisher, receives standby and resumes live frames on the same graph. |
| OBS capture module | Windows 11 x64 build 26300, OBS 33.0.1. OBS lists the camera and renders distinct marker positions. A five-second composited output check measured 30.0 fps. |
| OBS desktop | A separate OBS 33.0.1 portable profile recorded a single scene through Video Capture Device. Decoding the MKV at 5 samples/second produced 26 live samples, 15 standby and 9 live after restart, following one startup sample. |
| Windows 10 x64 | Awaiting a Windows 10 test target. Repeat the installer, OBS recording and 30-minute checks there. |
| MSI payload | Windows Installer extracted the x64 MSI successfully. The extracted desktop passed its button-driven output test. Its DirectShow probe received 40 live and 19 standby samples with zero sample errors. |
| Windows 11 soak | OBS 33.0.1 rendered the moving pattern for 1,800.07 seconds at 30.0 fps. |
| Installer lifecycle | The 0.1.0 machine-wide MSI installed and repaired successfully. Upgrading to 0.2.0 retained the registered camera. OBS received the Pocket 4 through the installed 0.2.0 binaries at 30.0 fps. Uninstall removed the filter DLL and capture-category entry. |
| Physical camera | OsmoPocket4 via Media Foundation, 1920 × 1080 at 30 fps. The capture helper published 90 samples in the direct test. A separate OBS capture session measured 30.0 fps for 10 seconds with producer loss and restart. No physical camera footage was saved. |
| Capture worker recovery | Force-terminating the app's active Pocket 4 worker triggered automatic reopening. The original IPC reader received frames from the same device in a new producer epoch. |
| Physical USB cycle | A three-minute test window ended with the Pocket 4 still live. No disconnect was observed. Repeat with the physical device and `camera_recovery_probe --usb-cycle OsmoPocket4`. |
| Remaining hardware tests | Sony HDMI power loss, no-signal behavior, sleep/resume, live person tracking at the church and four-hour production soak remain pending. |

## Tracking build 0.3.0

All 10 native tests passed, including smoothing, crop bounds, wide-view fallback, and manual lock when another person remains in frame. The detector and crop renderer ran on a 1280 × 720 validation image with an off-center person. The isolated OBS 33.0.1 source received the reframed pixels at 30.0 fps while the crop reached 1.35× and moved right. The validation image used the public-domain NASA astronaut photograph distributed by scikit-image. [Image attribution](https://scikit-image.org/docs/0.20.x/api/skimage.data.html#skimage.data.astronaut)

## Framing build 0.3.1

All 13 native tests passed. In simulated 1080p framing, the crop changed by less than one pixel through a sustained sideways hand extension and a brief overhead gesture. Sustained walking triggered a gradual pan and zoom adjustment within the configured speed limits. The High setting held steady during a stance shift that triggered reframing at Low.

## Centering option in build 0.3.2

All 15 native tests passed. Enabling Center subject moved the crop toward the locked person's center within the existing tilt limit and kept the zoom steady. A separate test kept the crop within the source frame when the subject stood near its edge.

## OBS audio in build 0.3.3

All 15 native tests passed. OBS 33.0.1 received 264,000 audio sample frames from the Windows 11 laptop's Realtek microphone array during 5.5 seconds of 1080p30 virtual video. The audio peak registered above silence. The test used a synthetic video pattern and kept only audio statistics. The Pocket 4 and church HDMI capture-card audio endpoints still need a physical-device check.

## Subject picker in build 0.4.2

All 17 native tests passed. The two-person fixture exercised detection, selection of the right-hand person, reframing while both people stayed visible in the picker, and unlocking. The lock tests covered a distractor crossing the tracked location, confident reacquisition after occlusion and an ambiguous pair during reacquisition. A live crowded-stage test remains pending.

## Appearance in build 0.4.3

All 19 native tests passed. Tests checked the theme menu, saved preferences, temporary preview overrides, and test-pattern output in Light mode. The four palettes were rendered at desktop size, and Light was also inspected in the compact layout.

## Crowded-scene lock in build 0.4.4

Native tests cover a mouse click across a preview update, weaker detections of a partly hidden locked subject, retaining the selected subject through a longer obstruction, and reacquiring them elsewhere in the frame. The two-person fixture verifies selection and unlock with the model and control protocol. Live crowded-stage testing remains pending.

## Production controls in build 0.5.0

All 24 native tests passed. The desktop test verified service profile restore and signed audio offsets. The real-detector fixture verified left/right stage filtering, held framing, preset recall, and subject recovery after restarting the worker. Windows Media Foundation found the generated clap peak in an MP4 with AAC audio. A live church rehearsal with the Pocket 4 or Sony capture card is still pending.

## Soft wide transition and video quality in build 0.5.1

All 29 native tests passed. The detector fixture confirmed that turning Auto track off gradually returns the live shot to wide. The desktop smoke test checked the quality panel and restored adjustments from a profile. An isolated OBS 33.0.1 session measured 30 fps and confirmed the adjusted brightness and grayscale pixels on the tracking fixture. The new filters are still to be evaluated on the church camera.

## OBS frame continuity in build 0.5.2

All 30 native tests passed on Windows 11. An empty device enumeration left the original capture worker and frame stream active. The DirectShow regression held the shared frame slots and observed continuous live samples, then verified standby and recovery after a publisher restart. OBS 33.0.1 loaded the candidate DLL and measured 30.02 fps over 12.29 seconds with zero standby frames during live playback, including four forced stalls. This used synthetic input. The Pocket 4 and church capture setup were unavailable for live verification.

## General virtual camera output in build 0.5.4

All 30 native tests passed on Windows 11. The DirectShow probe confirmed that the output status changes when a generic capture graph starts and stops. OBS 33.0.1 received the tracked output at 1080p30 and reported disconnected after the source closed. The person detector acquired a rear-facing subject in a still image and accepted a manual lock on that person in a two-person fixture. The fixture used a cropped and resized photo by Biswarup Ganguly. Live turns and vMix operation remain unverified. [Rear-facing photo and license](https://commons.wikimedia.org/wiki/File:Man_Standing_-_Back_View_-_Kolkata_2011-01-25_0239.JPG)

The smoke and soak harnesses use OBS itself or its installed capture module. They use scoped per-user test registration when exercising a development build on a machine without a registered camera. Machine-wide deployment is exercised separately through the MSI lifecycle test. The repository includes a Windows CI job. Its remote run status must be checked after pushing to a GitHub repository.

## Subject memory and live console in build 0.6.0

All 117 native tests passed on Windows 11. `track_replay` ran the tracker on OpenCV's 795-frame `vtest.avi` pedestrian clip from 24 starting points, with identities labeled by eye every half second. The previous tracker followed the wrong person in 23% of followed samples and missed a visible subject in 214 samples. This build measured 2% and 8. The clip was also used to find and fix faults during development, so expect lower accuracy on new scenes. The remaining errors were mostly between people in similar clothing. The two-person fixture confirmed that a replacement capture worker recognizes the locked subject from views passed in memory. On the development PC with a live camera, the capture worker used 1.35 CPU cores and 202 MB, compared with 1.25 cores and 83 MB before. Stage lighting, matching robes or suits, and a live service remain untested.

## Release gate

- [ ] Record machine-wide install, repair, OBS enumeration and uninstall on each supported Windows version.
- [x] Record the Windows 11 30-minute OBS run. Windows 10 was deferred by the operator.
- [x] Verify upgrade from 0.1.0 to 0.2.0 on Windows 11.
- [ ] Complete signing and distributor license review before public distribution.
- [ ] After this milestone, run the physical-camera, tracking and four-hour acceptance matrix against the target Sony and USB capture hardware.
