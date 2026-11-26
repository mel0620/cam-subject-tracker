# Cam Subject Tracker

**Complete Build Plan and Engineering Specification**  
**Revision:** 1.0  
**Prepared:** 2026-11-26  
**Primary target:** Windows 10/11 x64, OBS Studio on Windows  
**Product category:** Standalone AI auto-framing desktop camera application  
**Status:** Implementation specification; not yet built or benchmarked

> **Primary workflow:** Sony Camera → HDMI → USB Capture Card → **Cam Subject Tracker** → **Cam Subject Tracker Camera** (registered virtual camera) → OBS Studio, using **Sources → Video Capture Device**.
>
> **Critical requirement:** Disconnecting the physical camera or capture card must **not unregister the virtual camera** or require deleting/readding the OBS source. The application must detect camera loss, provide a continuous fallback video feed, automatically rescan, reconnect to the *correct* device, and resume tracking.

---

## 1. Product goal and definition of done

Create a reliable standalone Windows desktop application that reads a fixed physical camera, detects and follows a selected speaker, performs smooth **digital** pan/tilt/zoom inside the original camera frame, and makes the processed feed appear in OBS as a standard camera device. The app is intended for church livestreams without a dedicated camera operator but is not limited to church use.

### Success criteria

1. A single 64-bit Windows installer registers the device named **Cam Subject Tracker Camera** and installs the desktop application.
2. OBS can select that device under **Video Capture Device**, independent of any OBS plugin, OBS WebSocket, or window capture.
3. The camera-processing app has exclusive or primary access to the physical camera feed; OBS takes video from the virtual camera, not from the physical capture source.
4. A subject can be locked by clicking a detection box in the preview, and framing follows the subject as they move *within the fixed camera's field of view*.
5. When tracking is disabled or lost, the app can fall back to a stable wide shot; framing is smoothed, not jerky.
6. USB unplug/replug, camera power loss, HDMI signal loss, camera format renegotiation, and app/OBS restart are handled without a crashed stream.
7. On physical source loss, OBS continues to see the virtual camera, displaying an app-supplied fallback frame, provided the tracking application's video service remains running.
8. After the source returns, the app reacquires the correct device and resumes automatically without user interaction in normal cases.
9. The app operates fully locally. It requires no cloud account, network connection, or image upload.
10. All deliverables include build scripts, tests, logs, third-party license notices, a Windows installer, and a recovery/rollback procedure.

### Out of scope for v1.0

- Mechanically moving the Sony camera or controlling a PTZ motor.
- Changing the Sony camera's optical focus; Sony autofocus remains camera-side.
- Tracking someone who leaves the camera's original field of view.
- Multi-camera production switching; phone apps; cloud recognition; face identification by name.
- Recording or broadcasting directly to livestream providers.
- Creating an OBS plugin as the primary output mechanism.

---

## 2. Locked architecture and tech stack

| Layer | Technology | Why / implementation note |
|---|---|---|
| Application and processing engine | **C++20, x64, MSVC** | One native codebase for low-latency video and precise lifecycle management |
| UI | **Qt 6 + QML / Qt Quick** | Native Windows desktop interface, controls, preview, device status |
| Camera input | **Media Foundation** (`MFEnumDeviceSources`, `IMFMediaSource`, `IMFSourceReader`) | Enumerate, select, negotiate, and read USB HDMI capture-card video |
| Camera hot-plug | **`CM_Register_Notification`** or **`RegisterDeviceNotification` + `WM_DEVICECHANGE`** | Windows Plug and Play events; combined with capture errors and watchdog checks |
| AI inference (baseline) | **ONNX Runtime C++ CPU execution provider** | Stable CPU-first implementation with Windows 10/11 support |
| AI acceleration (later) | **ONNX Runtime DirectML**; optionally Windows ML on supported newer Windows 11 builds | Do not require a modern discrete GPU for the MVP |
| Person/face models | **Small redistributable ONNX detector(s), selected only after weight-license review** | Separate model adapter; avoid bundling legally restricted weights |
| Multi-frame tracking | **Kalman motion filter + IoU/appearance-assisted association; ByteTrack-style logic if needed** | Maintain subject track ID between detections |
| Framing controller | **C++ stateful controller with smooth damping, hysteresis, dead zones, predictive centering** | Operator-like movements at output FPS |
| Crop and scaling | **Direct3D 11 + HLSL**, with optional CPU fallback | Crop a wide frame into an output frame efficiently |
| Virtual output on Windows 10/11 | **64-bit DirectShow virtual video capture source filter (COM DLL)** | OBS documents DirectShow-compatible capture-device support |
| IPC between app and virtual camera | **Named shared-memory frame ring + synchronization events + versioned metadata** | Avoid transmitting raw video through TCP or a browser stack |
| Optional future Windows 11 backend | **Media Foundation `MFCreateVirtualCamera` / custom media source** | Add only after verifying target build/OBS behavior; not required for Windows 10 MVP |
| Build/dependencies | **CMake, Ninja/MSVC, vcpkg or locked package manager** | Repeatable native builds |
| Installer | **WiX Toolset** | Signed x64 installer, COM registration/unregistration, clean upgrades |
| Tests | **GoogleTest/GoogleMock + Windows integration harness** | Unit, simulated-device, virtual-camera and reconnect tests |
| CI | **GitHub Actions Windows runner** | Lint, build, unit tests, installer artifact; real camera tests remain manual or run on a dedicated hardware agent |

### Technical decisions / corrections

- **A user-mode DirectShow COM source filter is the MVP virtual-camera endpoint, not a kernel-mode camera driver.** It must be registered under the correct video input device category and verified in OBS. COM registration commonly requires installation privilege. Do **not** undertake kernel driver development for v1.0.
- **Microsoft recommends Media Foundation for new capture applications**, so use it for *physical camera input*. DirectShow is deliberately used only for the compatibility-sensitive OBS camera endpoint.
- **Windows ML is not a mandatory v1.0 dependency.** Keep the inference layer behind an abstraction. ONNX Runtime CPU is the first working baseline; test optional DirectML, then consider the newer Windows ML execution-provider catalog on compatible Windows 11 versions.
- **Qt license obligations must be reviewed** before packaging. For an LGPL-compatible distribution, dynamically link eligible Qt modules and comply with notices/relinking obligations; verify each Qt component separately. Commercial Qt licensing is another option.
- **Do not bundle Ultralytics YOLO or InsightFace/SCRFD pretrained weights without a license review.** Model *code* and pretrained *weights* may have different permissions. Choose explicitly licensed weights or train a permitted model.

### Reference architecture

```text
+-----------------------------+             +-----------------------------+
| Sony camera                 |             | OBS Studio                  |
| HDMI -> USB capture adapter |             | Video Capture Device       |
+-------------+---------------+             | 'Cam Subject Tracker Camera'|
              |                             +--------------^--------------+
              v                                            |
+-------------+--------------------------------------------+--------+
| CAM SUBJECT TRACKER (user application / engine process)           |
|                                                                   |
|  Camera Manager -> Capture Worker -> Frame Queue                   |
|       ^                  |                                         |
|       |                  +--> AI Detector -> Tracker / Target Lock  |
|       |                                      |                      |
|       |                             Framing Controller            |
|       |                                      |                      |
|       +-- Recovery Manager         D3D11 Crop / Renderer         |
|                                              |                    |
|                                 Processed Frame Publisher        |
|                                              |                    |
|                         Shared-memory Ring + Health / Heartbeat   |
+----------------------------------------------+--------------------+
                                               |
                                               v
                          +--------------------+------------------+
                          | DirectShow Virtual Camera COM DLL      |
                          | Stable device registration            |
                          | Reads latest processed/fallback frame |
                          | Serves timestamps + agreed format     |
                          +---------------------------------------+
```

**Core separation:** Physical capture can disappear while the virtual camera remains registered and supplies synthetic fallback frames. The virtual filter must never directly acquire the USB capture card or own the AI inference engine.

---

## 3. Platform scope and compatibility contract

- **v1.0 OS:** Windows 10 x64 and Windows 11 x64, with compatible USB capture card drivers. Do not claim support for every Windows build until validated.
- **OBS target:** Currently supported x64 OBS releases; test exact selected release versions in the compatibility matrix. Avoid tying the app to OBS internal APIs.
- **Input:** 720p/1080p at 30 FPS minimum target; optionally 4K input when the capture device exposes it and hardware supports processing.
- **Virtual output baseline:** 1920 × 1080, 30 FPS, 16:9; optionally 1280 × 720 / 30 FPS and 1920 × 1080 / 25 FPS after negotiation testing.
- **Color format:** Start with a simple, broadly compatible uncompressed media type (for example RGB32) for the first virtual-camera proof. Test and add NV12/YUY2 output only when compatible and correct; avoid declaring unsupported media types.
- **Audio:** v1.0 virtual camera is **video-only**. Use a separate audio source in OBS and adjust OBS audio sync offset after measuring end-to-end video latency. Verify whether the HDMI capture card exposes a separate audio interface when the application owns the video interface.
- **Input device selection:** Store a Windows device symbolic link plus USB hardware identifiers where available; do not use the current enumeration index.
- **Avoid camera feedback loops:** Never permit the app's own virtual camera to be selected as its physical input.
- **No guarantees based only on CPU model:** Benchmark the actual Ryzen/graphics/capture-card combination before choosing the default model, detector FPS and crop pipeline.

---

## 4. Modules and public contracts

### 4.1 `device_manager`

Responsibilities:
- Enumerate available physical video devices via Media Foundation.
- Exclude the product's virtual camera from candidate inputs.
- Show friendly name, source ID, available resolution, FPS, pixel formats and current status.
- Remember preferred source with a stable identity strategy.
- Notify UI and recovery controller when devices arrive, disappear or change.

Suggested interfaces:

```cpp
struct CameraDevice {
    std::wstring symbolicLink;
    std::wstring friendlyName;
    std::wstring hardwareId;        // optional, never assume guaranteed
    std::wstring serialNumber;      // optional
    bool isOurVirtualCamera = false;
};

struct CaptureFormat {
    uint32_t width;
    uint32_t height;
    uint32_t fpsNumerator;
    uint32_t fpsDenominator;
    VideoPixelFormat pixelFormat;
};

class IDeviceManager {
public:
    virtual std::vector<CameraDevice> Enumerate() = 0;
    virtual void SetPreferredCamera(std::wstring deviceId) = 0;
    virtual ~IDeviceManager() = default;
};
```

### 4.2 `capture_engine`

Responsibilities:
- Acquire the selected hardware source; negotiate a supported format.
- Timestamp frames using a monotonic time source and preserve native capture timing when available.
- Convert formats in one well-defined place; pass frames by pooled buffer references, not unnecessary copies.
- Stop gracefully on disconnect, source-reader errors, signal loss or pipeline stall.
- Implement a single-writer bounded frame queue; never accumulate latency behind slow AI inference.
- Use a **capture session generation ID** so late callbacks from a former device instance cannot corrupt a new session.

**Important:** Hot-plug callbacks must never block UI, COM callbacks, the renderer, or OBS output. On teardown, cancel outstanding reads, release the old media source, wait for readers safely and create a **fresh** source on reconnect.

### 4.3 `ai_engine`

Responsibilities:
- Detect people in frames using a small ONNX model licensed for intended distribution.
- Add face detection if a properly licensed model is available; use face boxes as a framing cue, not as a permanent biometric identity database.
- Match detections to tracks; output confidence, bounding boxes, landmarks if available, and internal track IDs.
- Downscale model input independently of output resolution.
- Run inference in its own worker; skip frames when overloaded. The rendering pipeline never waits synchronously for inference.
- Support runtime provider fallback if the accelerated provider cannot initialize or fails.

Suggested contract:

```cpp
struct Detection {
    RectF boxNormalized;
    DetectionClass klass;       // Person or Face
    float confidence;
};

struct SubjectTrack {
    uint64_t trackId;
    RectF bodyBoxNormalized;
    std::optional<RectF> faceBoxNormalized;
    float confidence;
    bool predictedOnly;
};

class ISubjectDetector {
public:
    virtual std::vector<Detection> Detect(const VideoFrame& frame) = 0;
    virtual ~ISubjectDetector() = default;
};
```

**Subject lock strategy:** User clicks an on-screen box. The system locks onto an internal track ID, associates new face/body detections using spatial continuity and optional non-identifying appearance cues, and refuses to jump immediately to another person. When uncertain, it transitions to lost-target behavior rather than switching arbitrarily.

### 4.4 `tracking_engine` and `framing_engine`

Maintain separate state for **who** the target is and **where/how** the virtual camera should frame it.

Framing inputs: subject bounding box, head location, predicted target velocity, input dimensions, output aspect ratio.

Framing outputs: normalized crop rectangle and smoothing state.

Required controls:
- Target mode: `Person`, `Face+Body` (when available), `Off`.
- Crop preset: `Wide`, `Medium`, `Close`, `Full Body`.
- Horizontal and vertical dead zones.
- Lead room in the subject's direction of travel.
- Subject-position bias, headroom and padding.
- Pan smoothing, zoom smoothing, acceleration limits.
- Maximum digital zoom and minimum crop size.
- Manual reset, freeze crop, and instant wide-view bypass.

Algorithm guidance:
1. Compute desired crop from subject box and preset; constrain to original image bounds.
2. Apply dead zone and hysteresis to ignore minor detection jitter.
3. Use critically damped smoothing / spring interpolation to approach crop center and size.
4. Clamp speed and acceleration; never generate crop outside the source image.
5. On temporary detection misses, predict conservatively using the last reliable motion state.
6. If lock confidence falls below threshold for a configured interval, hold briefly, then transition smoothly to wide shot.
7. Never automatically replace the locked subject with an unrelated person solely because they are larger or nearer the center.

### 4.5 `renderer`

- D3D11 texture pipeline; compile HLSL crop/scale shader.
- Keep frame buffer ownership deterministic; use double/triple buffering.
- Render overlay diagnostics only in **local preview**, never in the OBS camera output by default.
- If physical capture is unavailable, render a **standby frame** from this same output pipeline.
- Provide a CPU fallback or explicit user-facing error when D3D11 device creation is unavailable.
- Handle D3D device removal/recreation independently from USB-device recovery.

### 4.6 `virtual_camera`

Implement an x64 DirectShow video source filter with:
- Proper COM registration / unregistration and `CLSID_VideoInputDeviceCategory` registration.
- Stable user-visible name: **Cam Subject Tracker Camera**.
- Exact output pin media-type negotiation, correctly-sized buffers, format metadata and timestamps.
- Well-defined START/RUN/PAUSE/STOP behavior and no blocking dependency on an active UI window.
- Shared memory IPC client. If the producer is missing/stale, serve the configured standby test frame without crashing OBS.
- Bounded wait; never allow the filter's output thread to wait indefinitely for an AI frame.
- Bitness-compatible registration for x64 OBS; no unsupported 32-bit support claims.
- Explicit frame timestamps and monotonically increasing presentation samples.

**Registration acceptance:** New OBS scene → `Sources` → `+` → `Video Capture Device` → `Cam Subject Tracker Camera` → preview renders. Test app restarts while OBS stays open.

The COM filter is *not* a hardware driver. A signed installer and, where needed, administrative elevation may be required for installation/registration. Treat antivirus/SmartScreen and security software compatibility as release testing concerns.

### 4.7 `ipc` and process health

A proposed V1 protocol:

```text
Header:
  magic = 'CST1'
  protocolVersion: uint32
  producerProcessId: uint32
  producerEpoch: uint64
  width / height / stride / format
  generation / frameSequence
  monotonicFrameTimestamp
  heartbeatTimestamp
  status: LIVE | RECONNECTING | NO_SIGNAL | NO_DEVICE | ERROR

Ring:
  N = 3 frame slots; single active producer, one or more readers
  each slot includes sequence, timestamp, payload length, pixel data
```

Rules:
- Version the header and validate shared-memory size and pixel layout before reading.
- Synchronize per-slot ownership with a documented seqlock/atomic or equivalent mechanism; never read a slot during a write.
- Prefer the latest completed frame; drop old frames rather than inducing latency.
- Use local-only named objects with restrictive Windows access-control lists.
- Isolate the COM filter from app crashes and invalid/partial ring state.
- If app restarts, a new producer epoch invalidates old frames; filter must reconnect to producer gracefully.

---

## 5. Automatic camera detection, refresh, and reconnection (mandatory)

This is a **first-class v1.0 feature**, not a post-release enhancement.

### 5.1 Understand the different failure modes

| Failure | What Windows/driver may expose | Recovery behavior |
|---|---|---|
| USB capture card unplugged | Plug-and-Play removal event; media source invalidated | Stop old capture session, virtual output stays alive, rescan, reopen on return |
| USB capture card replugged | Plug-and-Play arrival; device may have new symbolic link | Debounced scan and identity match; create new media source |
| Sony camera powered off | Capture card may stay enumerated; video stops or becomes black/test pattern | Frame-stall / source-error / signal-state detection; retry source, rescan only when necessary |
| HDMI cable unplugged | Usually no USB device removal; capture device may emit black/blue/frozen frame | Treat as probable signal loss using card status where exposed, otherwise configurable heuristics |
| Capture card temporarily locked by another process | Device open/read error | Warn user; retry with backoff; do not select another arbitrary device |
| Source pixel format/resolution changes | Media type renegotiation or read error | Re-negotiate format, recreate dependent buffers, continue same virtual output format |
| Laptop/PC sleep and resume | Media device invalidation, D3D reset or stale capture callbacks | Reinitialize capture/renderer in orderly sequence |
| USB power saving or driver reset | Short disconnect / frame timeout | Recover using same state machine and telemetry |
| OBS remains open when app restarts | Producer heartbeat ends; filter still registered | Virtual filter serves placeholder; reconnects to new producer epoch |

**Do not assume USB events detect HDMI signal loss.** USB capture cards can remain fully connected while producing black frames. If the capture card's SDK exposes signal-lock state, use it. Otherwise distinguish *confirmed disconnection* from *suspected no signal*, and avoid declaring a valid dark scene disconnected solely because pixels are black.

### 5.2 Device monitoring mechanisms

Implement all of the following:

1. **Primary:** `CM_Register_Notification` or `RegisterDeviceNotification` / `WM_DEVICECHANGE` for relevant video-device interface arrivals/removals.
2. **Identity validation:** `MFEnumDeviceSources` and the device symbolic-link attribute; use stable hardware identifiers and serial numbers if exposed.
3. **Capture health:** Check each read failure, source-reader status and time since the most recent valid frame.
4. **Last-frame age:** Separate callback liveness from whether new image data exists.
5. **Fallback polling:** Periodic rescan (proposed every 5–10 seconds) while missing; event-triggered scans should be faster. Device enumeration must not block the render or UI threads.
6. **Signal heuristics:** Optional long-duration all-black, unchanging or test-pattern detection. Expose confidence; false positives must not force a live stream offline without an appropriate threshold/user policy.
7. **Manual:** `Refresh Devices`, `Reconnect Camera`, and `Switch Camera` actions in the UI.
8. **Renderer health:** D3D device-removed errors handled separately, to avoid misreporting camera disconnection.

### 5.3 Camera recovery state machine

```text
                     +---------+
                     | STARTUP |
                     +----+----+
                          |
                          v
                     +----+----+
       manual refresh| SCANNING|<---------------------------+
           +-------->+----+----+                            |
           |              | camera found                   |
           |              v                                |
           |         +----+------+                         |
           |         | CONNECTING|                         |
           |         +----+------+                         |
           |              | initialization successful      |
           |              v                                |
           |         +----+------+                         |
           |         | STREAMING  |                         |
           |         +----+------+                         |
           |              | disconnect/stall/error         |
           |              v                                |
           |       +------+--------+                       |
           +-------| RECONNECTING  |-- retry/backoff ------+
                   +------+--------+                       |
                          | no matching device             |
                          v                                |
                   +------+--------+                       |
                   | WAITING_DEVICE|-----------------------+
                   +---------------+   plug-and-play event

User can switch to STOPPED explicitly; this prevents automatic reopening.
```

Use distinct status detail codes:

- `NO_DEVICE` (capture card physically not enumerated)
- `NO_SIGNAL` (USB adapter present but HDMI signal is missing/suspected missing)
- `ACCESS_DENIED` / `DEVICE_BUSY`
- `FORMAT_NEGOTIATION_FAILED`
- `CAPTURE_STALLED`
- `RENDERER_FAILURE`
- `MODEL_INIT_FAILED`
- `OUTPUT_NOT_REGISTERED`
- `RECONNECTING`

**Do not collapse all errors into “Camera disconnected.”**

### 5.4 Suggested timing policy (user-configurable; validate on hardware)

| Event | Proposed initial policy |
|---|---|
| Device change event | Queue asynchronous rescan after ~300–750 ms debounce |
| Last successful video frame | Mark degraded after ~1 second without fresh frames |
| Capture stall | Start recovery after ~2 seconds without recoverable frames |
| Retry intervals | Exponential backoff: 1, 2, 4, 8, 15, 30 seconds; cap at 30 seconds |
| Retry on new arrival event | Reset backoff and attempt immediately after debounce |
| Detect suspected frozen video | Require a longer, configurable period and extra evidence; never trust identical-frame detection alone |
| Fallback frame after stall | Show configured standby frame after short hold (e.g. 1–2 seconds) |
| Auto-resume after device return | Require several valid consecutive frames before returning to live output |
| Resumed tracking | Reinitialize tracker; only re-lock automatically when sufficiently confident the same target is present |

Do not persist retry-count lockouts indefinitely. Continue bounded attempts until the user stops capture, selects a new device or the process exits. Do not hammer unavailable devices in a tight loop.

### 5.5 Reconnect implementation sequence

1. Receive PnP event, Media Foundation error or health timeout.
2. Atomically mark the active capture generation unavailable; stop publishing stale live frames.
3. Keep the DirectShow virtual camera registered and publish the standby/wide-safe frame at the configured output FPS.
4. Cancel pending capture reads, release Media Foundation objects on their correct owning thread/apartment, and invalidate queued frames for the old generation.
5. Schedule a debounced scan without blocking the UI/renderer.
6. Identify the previously selected physical camera by stable identity, first exact symbolic link, then stronger available hardware/serial match; never silently choose an unrelated camera.
7. Reopen a fresh media source, renegotiate resolution/FPS, recreate textures/buffers as needed.
8. Read and validate several consecutive frames; update capture status to `STREAMING`.
9. Reset motion predictor and tracker as appropriate; prevent a large first-frame pan jump.
10. Crossfade or smoothly restore the image from the standby view; optionally resume the previous target lock only with adequate evidence.
11. Clear warning banners, retain reconnect event in diagnostics, resume live video in OBS automatically.

### 5.6 Device preference behavior

Settings:

- `autoDetectCameras: true`
- `autoReconnect: true`
- `reconnectPreferredOnly: true` (default; safety first)
- `allowAutomaticFallbackDevice: false` (default)
- `refreshOnResume: true`
- `standbyOutputEnabled: true` (mandatory default)
- `standbyStyle: "neutral_message"` (can choose wide-screen custom image or solid color)
- `resumeTrackingAfterReconnect: "safe_if_confident"`
- `keepEngineRunningInTray: true`

**UI:** Camera device dropdown, live/missing/suspected-no-signal indicator, `Refresh Devices`, `Reconnect`, `Auto Reconnect` toggle, last reconnect result, retry countdown, and message such as `USB capture card missing. OBS is still receiving standby video.`

### 5.7 Recoverability guarantees vs limitations

- The **virtual camera's device registration should remain stable** when the physical camera disconnects. Its frames can continue only while the virtual-camera filter and output producer/fallback mechanism are alive.
- DirectShow capture-device enumeration and filters can differ across OBS/Windows versions. Test device discovery in the actual OBS builds used for release.
- With some capture hardware, exact HDMI-signal loss is **not reliably observable**. Show `Possible signal loss` rather than falsely asserting physical unplug.
- Replugging into a different USB port can create a different device identity. Prefer explicit confirmation rather than connecting to the wrong source.
- No app can guarantee recovery from a faulty USB controller, failing capture-card driver, disconnected USB power, or Windows-level device failure; report actionable errors and continue safe retrying.

---

## 6. UI/UX specification

### Main window: `Camera & Tracking`

```text
+--------------------------------------------------------------------------+
| Cam Subject Tracker                           [Live] [OBS Camera: Ready]  |
+--------------------------------------------------------------------------+
|  Input Camera: [USB Video Capture Device v] [Refresh] [Reconnect]         |
|  Format: [1920x1080 @ 30fps v]       Auto Reconnect: [ON]                  |
+---------------------------------------+----------------------------------+
|                                       | Subject Tracker                  |
|             VIDEO PREVIEW             | [Tracking: ON]                   |
|    [bounding boxes shown here]        | [Lock Subject] [Reset/Wide]      |
|                                       | Mode: Face + Body                |
|                                       | Framing: [Medium v]              |
|                                       | Speed [--------o----]            |
|                                       | Max Zoom [----o--------]         |
|                                       | Lost Target: [Wide shot v]       |
+---------------------------------------+----------------------------------+
| Input: LIVE | AI: 9 detections/s | Output: 1080p30 | Dropped: 0.2%        |
+--------------------------------------------------------------------------+
```

Other tabs:

- **Output:** Virtual camera name/status; output size/FPS; start on launch; placeholder configuration; OBS setup help; registration diagnostics.
- **Detection:** Person and face model, provider (CPU/DirectML), sensitivity, preview boxes, subject-lock settings.
- **Framing:** Wide/medium/close-up presets, headroom, dead zones, follow speed, zoom limit, target-loss behavior.
- **Devices & Recovery:** Auto reconnect, preferred camera, refresh interval, signal-loss strategy, retry status/history.
- **Performance:** Capture FPS, AI FPS, render FPS, publisher FPS, end-to-end processing latency estimate, GPU/CPU usage where measurable, frame drop counters.
- **Logs & About:** Export sanitized logs; troubleshooting; app/model licenses and versions.

### Minimize and shutdown behavior

- Closing the **window** should minimize to tray by default while camera output is active, rather than silently shutting down the stream.
- Provide explicit `Stop Camera Output` and `Exit` menu items.
- Tray menu: `Open`, `Tracking On/Off`, `Wide Shot`, `Reconnect Camera`, `Exit`.
- Auto-start with Windows is **opt-in**. Never silently run as an elevated process after installation.

---

## 7. Performance, latency and safety

### Data flow and thread isolation

```text
UI Thread (Qt/QML)             [never do inference/capture reads here]
Device Monitor Worker         [PnP events + debounce + enumerations]
Capture Worker                [Media Foundation reads, timestamps]
AI Worker                     [downscale + asynchronous ONNX inference]
Tracking/Framing Worker       [track updates + motion smoothing]
Render Worker                 [D3D crop + standby renderer]
IPC Publisher                 [publish latest completed frame]
OBS Virtual Camera Filter     [separate process loaded inside OBS]
```

Rules:
- Every cross-thread queue must be bounded and have an explicit frame-dropping policy.
- Preserve stable **30 FPS** publication even when AI runs at 5–15 FPS by interpolating target position between detections.
- AI slowdowns must not freeze the OBS output.
- Set a fixed memory budget and report queue depth / dropped frames.
- Avoid transferring images to CPU if a safe GPU-resident path is available; prioritize correct implementation first.
- Do not enable cloud AI inference.
- Log recovery events without storing camera footage or facial imagery.
- Keep a manual `Wide Shot` button usable even if the AI engine crashes.

### Performance preset defaults (targets, not promises)

| Preset | AI detector | Virtual output | Priorities |
|---|---:|---|---|
| Eco | ~5 FPS | 1080p30 | CPU and stability |
| Balanced | ~10 FPS | 1080p30 | Default target |
| Quality | ~15 FPS | 1080p30 | GPU preferred; best responsiveness |

### Initial benchmark goals

- Source-to-virtual-camera processing overhead target: **under 150 ms at p95**, measured separately from Sony HDMI/capture-card and OBS encoder delay.
- Virtual output: maintain 30 FPS where the hardware allows, including during reconnection standby.
- No unbounded memory growth over a continuous **4-hour** session.
- No unresponsive GUI during reconnect or rescan.
- CPU and GPU targets must be set **after first hardware profiling**, not assumed.
- Reconnect duration should be measured from *actual reappearance of the capture device* to live video restored; report median and p95 across trials.

### Digital zoom caution

For a 1080p physical input, a 2× digital crop has only approximately 960 × 540 source pixels before upscaling to 1080p output. For genuine 1080p-quality 2× crop, use a 4K camera-to-capture-card pipeline. Provide a default conservative zoom limit for 1080p input.

---

## 8. Repository layout

```text
cam-subject-tracker/
├── README.md
├── LICENSE
├── NOTICE.md
├── CMakeLists.txt
├── CMakePresets.json
├── vcpkg.json                 # or lockfile of chosen dependency manager
├── .github/
│   └── workflows/
│       ├── windows-build.yml
│       └── release.yml
├── cmake/
├── apps/
│   └── desktop/
│       ├── main.cpp
│       ├── AppController.cpp
│       └── qml/
│           ├── Main.qml
│           ├── pages/
│           │   ├── CameraPage.qml
│           │   ├── OutputPage.qml
│           │   ├── TrackingPage.qml
│           │   ├── RecoveryPage.qml
│           │   └── DiagnosticsPage.qml
│           └── components/
├── libs/
│   ├── core/                  # lifecycle, states, clocks, settings
│   ├── devices/               # Media Foundation enumeration + PnP
│   ├── capture/               # Media Foundation source reader
│   ├── inference/             # ONNX Runtime and model adapters
│   ├── tracking/              # subject association and target lock
│   ├── framing/               # smoothing and crop controller
│   ├── render/                # D3D11 shaders and texture management
│   ├── recovery/              # retries and state machine
│   ├── ipc/                   # shared memory + health heartbeat
│   └── diagnostics/           # logs, metrics, export
├── virtual-camera/
│   ├── dshow/
│   │   ├── VirtualCameraFilter.cpp
│   │   ├── CameraOutputPin.cpp
│   │   ├── ComRegistration.cpp
│   │   └── VirtualCamera.def
│   └── mf-win11-experimental/  # optional, not required for v1
├── shaders/
│   ├── CropScale.hlsl
│   └── ConvertColor.hlsl
├── models/
│   ├── README.md
│   ├── models.manifest.json   # model source, hash, redistribution license
│   └── .gitkeep
├── installer/
│   ├── windows.wxs
│   ├── upgrade-tests/
│   └── scripts/
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── camera_simulator/
│   ├── obs_virtual_camera/
│   └── hardware_checklist.md
├── docs/
│   ├── architecture.md
│   ├── recovery_state_machine.md
│   ├── virtual_camera_contract.md
│   ├── development.md
│   ├── release_checklist.md
│   └── troubleshooting.md
└── tools/
    ├── virtual_cam_probe/
    ├── test_frame_producer/
    └── diagnostics_export/
```

---

## 9. Build order and engineering milestones

**Do not implement the entire system at once.** Each milestone must build, run, include tests, and meet the stated exit gate before progressing. This prevents an AI model working while the fundamental OBS virtual-camera integration is broken.

### Milestone 0: Repository and reproducible native environment

Tasks:

- [ ] Initialize Git repository with a clean `main` branch and `develop` workflow or short-lived feature branches; do not code directly to `main`.
- [ ] Create Windows x64 C++20 CMake project with pinned dependencies.
- [ ] Build a Qt 6 QML app that opens and shows version/device diagnostics.
- [ ] Integrate GoogleTest and a GitHub Actions Windows build job.
- [ ] Provide a one-command local build via CMake presets.
- [ ] Write `.gitignore` for builds, model binaries, generated files, credentials and artifacts.
- [ ] Create an initial third-party licensing inventory.

Exit gate: Fresh Windows developer machine can clone, configure, compile and start the desktop app from README steps.

### Milestone 1: Virtual camera recognized by OBS (highest priority)

Tasks:

- [ ] Implement x64 DirectShow capture-source COM filter.
- [ ] Register under Windows video input category and set stable friendly name.
- [ ] Create test-frame publisher: color bars, clock or moving pattern at 1080p/30.
- [ ] Implement IPC connection and frame consumption; isolate OBS process from app crashes.
- [ ] Ensure correct timestamps, buffer lengths, negotiation and filter shutdown.
- [ ] Open OBS, add `Video Capture Device`, choose **Cam Subject Tracker Camera** and verify live test frames.
- [ ] Kill/restart test producer while OBS stays open; verify placeholder/recovery.
- [ ] Create first MSI installer and an uninstall test for COM registration.
- [ ] Prove behavior on both Windows 10 and Windows 11, not only one development computer.

Exit gate: OBS consistently finds the camera after installation and receives stable test frames for at least 30 minutes, without Window Capture or an OBS plugin.

### Milestone 2: Sony/capture-card input with manual pass-through

Tasks:

- [ ] Enumerate physical cameras and list supported modes.
- [ ] Read frames from selected capture card via Media Foundation.
- [ ] Exclude the Cam Subject Tracker virtual device from the input list.
- [ ] Add Qt live preview and passthrough virtual output.
- [ ] Implement timestamping, format conversion, bounded queues.
- [ ] Save/reload preferred device and selected format.
- [ ] Provide user-facing errors for device busy/access denied/no compatible format.
- [ ] Verify audio remains correctly configured as a separate OBS source.

Exit gate: Real Sony video enters the app and appears in OBS through the virtual device, with no AI yet.

### Milestone 3: Auto-detect, refresh and auto-reconnect (must ship in MVP)

Tasks:

- [ ] Implement PnP registration and corresponding cleanup.
- [ ] Add scan debouncing, preferred-device identity handling and retry backoff.
- [ ] Detect source-reader failures, stale frames and invalidated capture devices.
- [ ] Distinguish USB removal from possible HDMI signal loss.
- [ ] Handle Media Foundation source teardown and recreation safely.
- [ ] Keep virtual camera output alive on a standby frame during loss.
- [ ] Implement `Refresh Devices`, `Reconnect Camera`, and status/error messages.
- [ ] Automatically restore the feed on successful reappearance without OBS reconfiguration.
- [ ] Handle app restart while OBS keeps its source configured.
- [ ] Test device unplug/replug, camera power cycles, HDMI unplug/replug, different USB ports, sleep/resume and multiple cameras.

Exit gate: Reconnect test matrix in §11 passes, and the OBS virtual camera remains available throughout normal physical-camera failure/recovery.

### Milestone 4: AI person detection and one-subject tracking

Tasks:

- [ ] Select a small ONNX person detector and **verify code/weight redistribution rights**.
- [ ] Integrate ONNX Runtime CPU and model preprocessing/postprocessing.
- [ ] Add async inference that does not block rendering.
- [ ] Show person bounding boxes in Qt preview.
- [ ] Implement click-to-lock, track IDs, association and target-loss behavior.
- [ ] Add confidence threshold and no-unintended-target-switch policy.
- [ ] Profile AI rate with the target church PC.

Exit gate: A selected person is followed reliably while walking within the camera frame; unknown/missing targets do not cause random subject changes.

### Milestone 5: Virtual pan, tilt and zoom

Tasks:

- [ ] Implement GPU crop-and-scale renderer with test-pattern reference frames.
- [ ] Add wide/medium/close presets and safe crop boundaries.
- [ ] Add pan/zoom smoothing, headroom, dead zones and configurable tracking speed.
- [ ] Add full-frame reset and lost-target-to-wide fallback.
- [ ] Ensure the renderer publishes exactly the fixed virtual-camera output format.
- [ ] Test horizontal walking, stop/start, crossing subjects, partial occlusion and reappearance.

Exit gate: Operator-like framing without major jitter, jumps or unintentional switching; manual wide shot works even when AI unavailable.

### Milestone 6: Face/body hybrid and performance optimization

Tasks:

- [ ] Evaluate a license-cleared face detector and incorporate face-box framing cues.
- [ ] Optionally add lightweight appearance descriptors without identifying or naming individuals.
- [ ] Integrate DirectML execution provider on compatible devices with CPU fallback.
- [ ] Benchmark frame copies, D3D texture access, model resolution and inference throttling.
- [ ] Implement Eco/Balanced/Quality presets and metrics dashboard.
- [ ] Test GPU device reset and model-provider failure recovery.

Exit gate: Meets measured performance goals on agreed reference hardware; no perceptible frame freeze when inferencing or reconnecting.

### Milestone 7: Production hardening and release

Tasks:

- [ ] Signed build (if code-signing certificate available), WiX MSI install/update/uninstall paths.
- [ ] QML responsive design, tray behavior, settings migration, first-run guide.
- [ ] Diagnostics export, error classification and recovery-event history.
- [ ] Versioned config/model manifest; pinned license inventory and NOTICE.
- [ ] 4-hour streaming soak tests with OBS recording, plus repeated camera reconnects.
- [ ] Hardware validation of supported Windows and OBS versions.
- [ ] Release ZIP for portable debugging **only if virtual-camera COM registration is handled explicitly**; normal end-user delivery should use installer.
- [ ] Publish installation, limitations, troubleshooting, known issues and rollback instructions.

Exit gate: Fully repeatable signed/unsigned release pipeline, documented test results and no blocking failures in the acceptance matrix.

---

## 10. Persistence and settings example

This is an **illustrative** JSON schema; evolve using versioned migrations. Save settings under the appropriate per-user application data folder, not inside Program Files.

```json
{
  "schemaVersion": 1,
  "input": {
    "preferredDeviceId": "<Windows device symbolic link>",
    "preferredHardwareId": "<optional hardware identifier>",
    "width": 1920,
    "height": 1080,
    "fps": 30,
    "autoDetectCameras": true,
    "autoReconnect": true,
    "reconnectPreferredOnly": true,
    "rescanIntervalSeconds": 8,
    "maxReconnectBackoffSeconds": 30,
    "refreshOnResume": true
  },
  "tracking": {
    "enabled": true,
    "mode": "person",
    "subjectLockMode": "manual",
    "preset": "medium",
    "maximumDigitalZoom": 1.6,
    "smoothing": 0.75,
    "lostSubjectAction": "smooth_wide",
    "resumeAfterReconnect": "only_when_confident"
  },
  "inference": {
    "provider": "cpu",
    "targetDetectionFps": 10,
    "modelId": "<licensed-onnx-model-id>"
  },
  "output": {
    "virtualCameraName": "Cam Subject Tracker Camera",
    "width": 1920,
    "height": 1080,
    "fps": 30,
    "fallbackMode": "standby_message",
    "keepOutputAliveWhenInputMissing": true
  },
  "app": {
    "minimizeToTrayWhileStreaming": true,
    "startWithWindows": false,
    "enableAnonymousTelemetry": false
  }
}
```

---

## 11. Verification and acceptance testing

### 11.1 Unit test suite

- [ ] Camera matching uses device identity, never list order.
- [ ] State machine honors all expected transitions; repeated identical events are idempotent.
- [ ] Retry backoff does not overflow, loop or permanently lock out reconnect.
- [ ] Crop rectangle always remains inside source image; no NaN/out-of-bounds values.
- [ ] Framing smoothing limits speed, acceleration, jitter and overshoot.
- [ ] Subject lock resists switching to nearby people; lost-target path is deterministic.
- [ ] Stale media samples from old capture generations are discarded.
- [ ] IPC reader handles version mismatch, corrupted frame metadata, killed producer and process restart.
- [ ] Invalid output media-type negotiation fails cleanly, without crashes.

### 11.2 Camera and OBS recovery matrix

| Test | Required behavior | Pass condition |
|---|---|---|
| Install app, then open OBS | Virtual camera appears | Device selectable; test-frame/live video renders |
| Unplug USB capture card during OBS recording | Output switches to standby | No crash; OBS source stays configured |
| Replug same USB port | Automatically reconnect | Live frame returns without deleting OBS source |
| Replug different USB port | Match safe preferred device where possible | Reconnect if uniquely identified, otherwise request confirmation |
| Turn Sony camera off (USB card stays connected) | Detect stall/possible signal loss | Status accurate; fallback when reliable; no infinite freeze |
| Turn Sony back on | Revalidate fresh frames | Video returns; tracking smoothly resumes or awaits safe re-lock |
| Disconnect HDMI only | USB device may remain present | Signal-loss handling without reliance on PnP removal |
| Reconnect HDMI | Recover signal | Live video restored where capture hardware supports it |
| Close Qt window during stream | Run in tray | Virtual video continues |
| Force-stop camera engine process | Virtual filter handles unavailable producer | No OBS crash; placeholder or documented fallback behavior |
| Restart app while OBS is open | Reattach to IPC | Live video recovers without readding source |
| Restart OBS | Stable registered device | App continues, device selectable in new OBS instance |
| Windows sleep/resume | Recreate invalid resources | Safe recovery without manual reconfiguration where driver permits |
| Two similar USB cameras connected | Preferred identity takes precedence | No silent switch to the wrong camera |
| Camera locked by another app | Device busy shown | No crash; appropriate retry/manual hint |
| AI model failure | Video pipeline continues wide | No broken OBS feed |
| GPU device reset | Renderer can restart/fallback | No persistent corruption or endless retry loop |
| OBS recording + 4-hour live session | Stability | No runaway memory, persistent deadlock or frame publisher stall |
| Upgrade, repair, uninstall | COM lifecycle correct | Upgrade retains settings and camera identity; uninstall removes virtual filter |

### 11.3 Definition of performance test reporting

For each run record:
- PC processor, RAM, GPU driver, Windows build, OBS build.
- Sony camera model, HDMI mode, capture-card make/model and driver version.
- Source format and virtual output format.
- Average/p95/p99 end-to-end extra processing latency (using a reproducible timestamp/motion test).
- Render FPS and frame drop rate.
- AI detection FPS and inference time distribution.
- CPU/GPU utilization and memory consumption.
- Number of reconnect attempts, recovery durations and error codes.
- Whether OBS ever required manual source deletion/readdition.

---

## 12. Installer, lifecycle, and security

### Installer behavior

1. Check supported Windows architecture and prerequisites.
2. Install app engine and dynamically linked Qt dependencies.
3. Install registered x64 DirectShow COM filter from a stable machine-wide location.
4. Create application shortcut and optional start-menu repair/uninstall entries.
5. Optionally start the application after install and test the virtual camera.
6. Preserve per-user configuration on upgrade; cleanly update the COM registration when CLSID or DLL changes.
7. On uninstall, stop active engine processes, unregister COM filter and remove binaries. Offer user-data cleanup separately.

### Runtime/security

- No administrator privileges required during everyday camera operation after successful installation, unless a specific device driver requires otherwise.
- No remote API, camera-image upload or recording by default.
- Restrict IPC objects to authorized local sessions/users.
- Do not log sensitive pixel buffers or facial embeddings.
- Model files must have pinned versions and checksums; ensure redistribution permission.
- Secure update/installer verification and predictable rollback.
- Treat Windows camera privacy permissions and device access errors as ordinary recoverable error classes.

### Upgrade policy

- Semantic versioning: `MAJOR.MINOR.PATCH`.
- Database-free local JSON configuration with migrations.
- Keep stable virtual-camera device CLSID and user-facing name across compatible upgrades.
- Release notes must flag OBS/Windows driver compatibility changes.

---

## 13. Known risks and mitigations

| Risk | Mitigation |
|---|---|
| DirectShow virtual filter appears on one PC but not another | Build standalone `virtual_cam_probe`; test real Windows 10/11 and OBS releases before AI development |
| Windows 11 Media Foundation virtual-camera API cannot be used on Windows 10 | Keep Windows 10 DirectShow backend for v1; add MF backend only as optional later |
| Capture card reports black frames on HDMI disconnect | Use device driver signal state where available, plus conservative heuristics and labeled uncertainty |
| USB unplug triggers a stale read callback | Per-session generation IDs, cancellation and strict teardown ownership |
| Tracking switches to a worship-team member | Explicit subject lock, no switch without confidence/confirmation |
| Detection rates too low on integrated GPU | CPU-first tiny model, downscaled inference, bounded queues, model throttling |
| Crop loses image detail | Conservative max zoom and 4K source option; no claim of optical zoom |
| Filter crashes OBS on producer exit | Strict IPC validation, bounded waits, repeated stop/restart stress tests |
| User closes app while livestreaming | Minimize to tray, explicit stop/exit and a fallback rendering path |
| Framework/model licenses block distribution | License review *before* choosing models and packaging Qt |
| Camera audio out of sync after processing | Use OBS audio sync offset based on measured pipeline latency |

---

## 14. Practical first-run user flow

1. Install `Cam Subject Tracker Setup.msi` and launch it.
2. Select **USB Video Capture Device** or the capture card detected from the Sony camera.
3. Confirm video appears in the application preview.
4. Confirm **Virtual Camera: Ready** and **Auto Reconnect: On**.
5. In OBS: `Sources` → `+` → `Video Capture Device` → choose **Cam Subject Tracker Camera**.
6. In app preview, click the Pastor's person box to lock tracking.
7. Choose `Medium` framing, moderate smoothing, a conservative maximum zoom and `Lost target → Smooth wide`.
8. During a service, keep the engine running, minimize app to tray if desired, and leave OBS taking only the virtual video feed.
9. If the camera cable disconnects, OBS should show the app's standby frame while the app scans/reconnects. After reconnection, live video returns automatically.
10. Use `Refresh Devices` if Windows has not made the physical capture card available again; manual refresh cannot repair a failed physical USB device or driver.

---

## 15. Coding-agent instructions: execution protocol

This section is intended to be given directly to a coding assistant, including Codex, for **actual implementation**.

**Project:** Cam Subject Tracker.  
**Objective:** Build a real, installable native Windows app that delivers a tracked Sony/capture-card feed to OBS as a true Video Capture Device.

### Non-negotiable instructions

1. **Build and verify in small phases.** Do not write placeholder modules and claim the app is complete.
2. **Virtual camera first.** Do not proceed to AI tracking until OBS recognizes the test-pattern virtual camera on target Windows test machines.
3. **Use native C++20/Qt6**. No Electron, web server, browser capture, Python runtime or virtual-camera cloud dependency in production.
4. **Physical camera input through Media Foundation; OBS output through DirectShow for v1**. Keep the virtual camera backend replaceable behind an interface.
5. **Camera auto-detect and reconnect are required for MVP.** Implement Windows device notifications plus frame-health monitoring, a bounded retry state machine and standby output.
6. Keep fixed virtual output format independent of input disappearance/reconnection.
7. Use a stable device identity. Never auto-connect to an unrelated camera merely because it is device #0.
8. Do not bundle AI models or components until their **redistribution and commercial-use rights** have been verified and documented.
9. Keep actual input video, virtual camera output, tracking state and UI on independent, bounded pipelines. Never block OBS waiting for inference.
10. Run compiler, unit tests, basic probe tests and relevant smoke tests after each milestone. Update documentation with actual build/test results.
11. If a test requires hardware unavailable to the agent, **do not pretend it passed**. Clearly mark hardware acceptance as pending and provide reproducible steps.
12. Provide concise per-milestone commit summaries and follow small feature branches. Never overwrite existing unrelated user changes.
13. Add substantive runtime error reporting and structured logs, including device IDs redacted for public exports.
14. Deliver a working `.msi` installer, source, dependency lock, license notices, build instructions and release checklist once the implementation is complete.
15. Preserve the architecture and recovery guarantees in this specification unless a demonstrably better implementation is justified and documented.

### First implementation prompt

> Start at **Milestone 0**, create the C++20/CMake/Qt6 Windows x64 repo and get a green native build. Then implement **Milestone 1**: create an actual x64 DirectShow virtual camera source filter that registers as `Cam Subject Tracker Camera` and sends a generated 1080p/30 FPS test pattern through shared-memory IPC. Add a minimal Windows installer and a repeatable OBS validation procedure. Do not start ONNX tracking until the camera device appears and works as `OBS → Video Capture Device`. Once passing, implement the Sony USB capture device adapter and mandatory camera disconnect auto-detection/reconnection state machine before AI features.

---

## 16. Authoritative technical references

- OBS Video Capture Sources (Windows DirectShow requirement): https://obsproject.com/kb/video-capture-sources
- Microsoft Media Foundation capture: https://learn.microsoft.com/en-us/windows/win32/medfound/audio-video-capture-in-media-foundation
- Microsoft handling video device loss: https://learn.microsoft.com/en-us/windows/win32/medfound/handling-video-device-loss
- Microsoft device notifications: https://learn.microsoft.com/en-us/windows/win32/devio/device-notifications
- Microsoft `CM_Register_Notification`: https://learn.microsoft.com/en-us/windows/win32/api/cfgmgr32/nf-cfgmgr32-cm_register_notification
- Microsoft DirectShow filter categories: https://learn.microsoft.com/en-us/windows/win32/directshow/filter-categories
- Microsoft DirectShow source filter guide: https://learn.microsoft.com/en-us/windows/win32/directshow/how-to-write-a-source-filter-for-directshow
- Microsoft `MFCreateVirtualCamera` (optional Windows 11): https://learn.microsoft.com/en-us/windows/win32/api/mfvirtualcamera/nf-mfvirtualcamera-mfcreatevirtualcamera
- Microsoft Windows-Camera virtual camera reference sample: https://github.com/microsoft/Windows-Camera/tree/master/Samples/VirtualCamera
- ONNX Runtime Windows platform: https://onnxruntime.ai/docs/get-started/with-windows.html
- ONNX Runtime source and license: https://github.com/microsoft/onnxruntime
- Qt open-source LGPL obligations: https://www.qt.io/development/open-source-lgpl-obligations
- Ultralytics license: https://www.ultralytics.com/license
- InsightFace model restrictions: https://github.com/deepinsight/insightface

---

**Build priority summary:** **OBS-recognized virtual camera → Sony capture passthrough → automatic camera loss/recovery → subject detection/lock → smooth auto-framing → GPU optimization → installer and release.**

**Requirement reminder:** The physical input may disconnect, but the virtual-camera device must remain registered and continue delivering fallback frames while the application or its output service remains alive. When Windows reports the chosen camera is available again, Cam Subject Tracker should restore live video without requiring the OBS source to be removed and re-added.
