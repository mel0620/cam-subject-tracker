"""Exercise OBS 33's installed Video Capture Device module in an isolated process.

Python is a test dependency only. Uses the libobs C ABI from obs-studio 33.0.1.
Existing OBS scenes, settings, recordings and profiles are not opened. Physical
inputs are opened only when explicitly selected by name.
"""
import argparse
from contextlib import ExitStack
import ctypes as c
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time
import winreg

PTR, STR, UINT, INT, BOOL = c.c_void_p, c.c_char_p, c.c_uint32, c.c_int, c.c_bool
CAMERA = "Cam Subject Tracker Camera"
CLSID = "{61C3D992-B10C-4BC2-A019-3C74CE38B78A}"
CATEGORY = "{860BB310-5D01-11D0-BD3B-00A0C911CE86}"
kernel = c.WinDLL("kernel32", use_last_error=True)


def temporary_registration(stack, library):
    """Add only absent per-user test keys, removing each new key on exit."""
    root = r"Software\Classes\CLSID"
    cls = f"{root}\\{CLSID}"
    instance = f"{root}\\{CATEGORY}\\Instance\\{CLSID}"
    for path in [cls, instance]:
        try:
            with winreg.OpenKey(winreg.HKEY_CLASSES_ROOT, path.removeprefix("Software\\Classes\\")):
                raise RuntimeError("Camera already registered. Use the installed camera test instead.")
        except FileNotFoundError:
            pass
    def set_values(path, values):
        with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, path, 0, winreg.KEY_WRITE) as key:
            stack.callback(winreg.DeleteKey, winreg.HKEY_CURRENT_USER, path)
            for name, value in values.items():
                winreg.SetValueEx(key, name, 0, winreg.REG_SZ, value)
    set_values(cls, {"": CAMERA})
    set_values(cls + r"\InprocServer32", {"": str(library), "ThreadingModel": "Both"})
    set_values(instance, {"CLSID": CLSID, "FriendlyName": CAMERA})


def activate_candidate(stack, library):
    """Redirect only this OBS test process to the DLL under test."""
    class ActCtx(c.Structure):
        _fields_ = [("size", UINT), ("flags", UINT), ("source", c.c_wchar_p),
                    ("architecture", c.c_uint16), ("language", c.c_uint16),
                    ("directory", c.c_wchar_p), ("resource", c.c_wchar_p),
                    ("application", c.c_wchar_p), ("module", PTR)]

    with tempfile.NamedTemporaryFile(dir=library.parent, suffix=".manifest", delete=False, mode="w") as manifest:
        stack.callback(Path(manifest.name).unlink)
        manifest.write(f"""<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity type="win32" name="CamSubjectTracker.ObsValidation" version="1.0.0.0"/>
  <file name="{library.name}"><comClass clsid="{CLSID}" threadingModel="Both"/></file>
</assembly>
""")
    kernel.CreateActCtxW.argtypes = [c.POINTER(ActCtx)]
    kernel.CreateActCtxW.restype = PTR
    cookie = c.c_size_t()
    ctx = kernel.CreateActCtxW(c.byref(ActCtx(c.sizeof(ActCtx), 0, manifest.name)))
    if ctx == PTR(-1).value:
        raise c.WinError(c.get_last_error())
    kernel.ReleaseActCtx.argtypes = [PTR]
    stack.callback(kernel.ReleaseActCtx, ctx)
    kernel.ActivateActCtx.argtypes = [PTR, c.POINTER(c.c_size_t)]
    kernel.DeactivateActCtx.argtypes = [UINT, c.c_size_t]
    if not kernel.ActivateActCtx(ctx, c.byref(cookie)):
        raise c.WinError(c.get_last_error())
    stack.callback(kernel.DeactivateActCtx, 0, cookie)


def verify_candidate_loaded(library):
    kernel.GetModuleHandleW.argtypes = [c.c_wchar_p]
    kernel.GetModuleHandleW.restype = PTR
    kernel.GetModuleFileNameW.argtypes = [PTR, c.c_wchar_p, UINT]
    module = kernel.GetModuleHandleW(library.name)
    path = c.create_unicode_buffer(32768)
    if not module or not kernel.GetModuleFileNameW(module, path, len(path)) or Path(path.value) != library:
        raise RuntimeError(f"OBS loaded {path.value or 'no filter'}, expected {library}")


class VideoInfo(c.Structure):
    _fields_ = [("module", STR)] + [(f, UINT) for f in
        ("fps_num", "fps_den", "base_w", "base_h", "out_w", "out_h", "format", "adapter")
    ] + [("gpu", BOOL), ("space", INT), ("range", INT), ("scale", INT)]


class VideoData(c.Structure):
    _fields_ = [("planes", PTR * 8), ("strides", UINT * 8), ("timestamp", c.c_uint64)]


Callback = c.CFUNCTYPE(None, PTR, c.POINTER(VideoData))


class AudioInfo(c.Structure):
    _fields_ = [("samples_per_sec", UINT), ("speakers", INT)]


class AudioData(c.Structure):
    _fields_ = [("planes", PTR * 8), ("frames", UINT), ("timestamp", c.c_uint64)]


AudioCallback = c.CFUNCTYPE(None, PTR, PTR, c.POINTER(AudioData), BOOL)


def start_audio(api, stack, obs_root, endpoint_name):
    # Stereo float at 48 kHz. Keep only a sample count and peak level.
    if not api("obs_reset_audio", BOOL, c.POINTER(AudioInfo))(c.byref(AudioInfo(48000, 2))):
        raise RuntimeError("OBS audio initialization failed")
    module = PTR()
    folder = obs_root / "core/win-wasapi"
    result = api("obs_open_module", INT, c.POINTER(PTR), STR, STR)(
        c.byref(module), str(folder / "win-wasapi.dll").encode(), str(folder / "data").encode())
    if result or not api("obs_init_module", BOOL, PTR)(module):
        raise RuntimeError(f"Cannot initialize OBS Audio Input Capture ({result})")
    source_type = b"wasapi_input_capture"
    props = api("obs_get_source_properties", PTR, STR)(source_type)
    if not props:
        raise RuntimeError("OBS Audio Input Capture properties unavailable")
    stack.callback(api("obs_properties_destroy", None, PTR), props)
    choices = api("obs_properties_get", PTR, PTR, STR)(props, b"device_id")
    count = api("obs_property_list_item_count", c.c_size_t, PTR)(choices)
    name = api("obs_property_list_item_name", STR, PTR, c.c_size_t)
    value = api("obs_property_list_item_string", STR, PTR, c.c_size_t)
    ids = [value(choices, i) for i in range(count)
           if name(choices, i).decode().casefold() == endpoint_name.casefold()]
    if len(ids) != 1:
        raise RuntimeError(f"OBS listed {len(ids)} exact matches for the selected input {endpoint_name!r}")

    data = api("obs_data_create", PTR)()
    stack.callback(api("obs_data_release", None, PTR), data)
    api("obs_data_set_string", None, PTR, STR, STR)(data, b"device_id", ids[0])
    source = api("obs_source_create_private", PTR, STR, STR, PTR)(source_type, b"Audio acceptance", data)
    if not source:
        raise RuntimeError("OBS could not create the selected audio input")
    stack.callback(api("obs_source_release", None, PTR), source)
    stats = {"frames": 0, "peak": 0.0}
    @AudioCallback
    def receive(_, __, sample, muted):
        audio = sample.contents
        stats["frames"] += audio.frames
        if audio.frames and audio.planes[0] and not muted:
            plane = (c.c_float * audio.frames).from_address(audio.planes[0])
            stats["peak"] = max(stats["peak"], max(map(abs, plane)))

    api("obs_source_add_audio_capture_callback", None, PTR, AudioCallback, PTR)(source, receive, None)
    stack.callback(api("obs_source_remove_audio_capture_callback", None, PTR, AudioCallback, PTR),
                   source, receive, None)
    set_output = api("obs_set_output_source", None, UINT, PTR)
    set_output(1, source)
    stack.callback(set_output, 1, None)
    return stats


def test(args, stack):
    binary = args.bin.resolve()
    device = None
    if args.physical_name:
        listed = json.loads(subprocess.check_output([binary / "camera_input.exe", "--list"]))
        matches = [d for d in listed["devices"] if d["name"] == args.physical_name]
        if len(matches) != 1:
            raise RuntimeError("Expected exactly one explicitly named physical camera")
        device = matches[0]["link"]
    obs_root = args.obs.resolve()
    library = binary / "CamSubjectCamera.dll"
    if args.temporary_registration:
        temporary_registration(stack, library)
    if args.check_flicker or args.check_obs_status:
        activate_candidate(stack, library)
    channel = f"ObsProbe.{os.getpid()}"
    os.environ["CST_PROBE_CHANNEL"] = channel
    plugin = obs_root / "core/win-dshow"
    os.chdir(obs_root / "bin/64bit")
    stack.enter_context(os.add_dll_directory(os.getcwd()))
    lib = c.CDLL(str(Path.cwd() / "obs.dll"))

    def api(name, result, *arguments):
        f = getattr(lib, name)
        f.restype, f.argtypes = result, arguments
        return f

    version = api("obs_get_version_string", STR)().decode()
    if not version.startswith("33."):
        raise RuntimeError(f"Test bindings require OBS 33.x, found {version}")
    startup = api("obs_startup", BOOL, STR, STR, PTR)
    if not startup(b"en-US", None, None):
        raise RuntimeError("OBS startup failed")
    stack.callback(api("obs_shutdown", None))
    info = VideoInfo(b"libobs-d3d11", 30, 1, 1920, 1080, 1920, 1080, 7, 0, False, 0, 0, 0)
    result = api("obs_reset_video", INT, c.POINTER(VideoInfo))(c.byref(info))
    if result != 0:
        raise RuntimeError(f"OBS D3D11 video initialization failed ({result})")
    module = PTR()
    result = api("obs_open_module", INT, c.POINTER(PTR), STR, STR)(
        c.byref(module), str(plugin / "win-dshow.dll").encode(), str(plugin / "data").encode())
    if result or not api("obs_init_module", BOOL, PTR)(module):
        raise RuntimeError(f"Cannot initialize installed OBS win-dshow ({result})")

    def expect_obs(connected):
        started = time.monotonic()
        while True:
            probe = subprocess.run([binary / "virtual_cam_probe.exe", "--output-connected", channel],
                                   creationflags=subprocess.CREATE_NO_WINDOW, capture_output=True, timeout=2)
            if not probe.stderr and probe.returncode == (0 if connected else 1):
                return time.monotonic() - started
            if time.monotonic() - started > 3:
                raise RuntimeError(f"OBS status did not become {'connected' if connected else 'disconnected'}")
            time.sleep(0.05)

    if args.check_obs_status:
        expect_obs(False)
    props = api("obs_get_source_properties", PTR, STR)(b"dshow_input")
    if not props:
        raise RuntimeError("OBS Video Capture Device properties unavailable")
    stack.callback(api("obs_properties_destroy", None, PTR), props)
    devices = api("obs_properties_get", PTR, PTR, STR)(props, b"video_device_id")
    count = api("obs_property_list_item_count", c.c_size_t, PTR)(devices)
    name = api("obs_property_list_item_name", STR, PTR, c.c_size_t)
    value = api("obs_property_list_item_string", STR, PTR, c.c_size_t)
    ids = [value(devices, i) for i in range(count) if name(devices, i) == CAMERA.encode()]
    if len(ids) != 1:
        raise RuntimeError(f"OBS listed {len(ids)} matching capture devices")
    data = api("obs_data_create", PTR)()
    stack.callback(api("obs_data_release", None, PTR), data)
    api("obs_data_set_string", None, PTR, STR, STR)(data, b"video_device_id", ids[0])
    source = api("obs_source_create_private", PTR, STR, STR, PTR)(b"dshow_input", b"Camera acceptance", data)
    if not source:
        raise RuntimeError("OBS could not create its capture source")
    source_lifetime = stack.enter_context(ExitStack())
    source_lifetime.callback(api("obs_source_release", None, PTR), source)
    set_output = api("obs_set_output_source", None, UINT, PTR)
    set_output(0, source)
    source_lifetime.callback(set_output, 0, None)
    audio = start_audio(api, stack, obs_root, args.audio_name) if args.audio_name else None

    lock = threading.Condition()
    counts = {"live": 0, "standby": 0, "other": 0}
    markers = set()
    tracking_fixture = args.tracking_fixture
    if tracking_fixture:
        # The test helper renders a public test image against a flat gray backdrop.
        # A 16:9 frame shifts into this region only as the crop follows the subject.
        temp = Path(stack.enter_context(tempfile.TemporaryDirectory()))
        controls = temp / "tracking.json"
        options = {"enabled": True, "revision": 1, "selection": 1, "zoom": 1.65,
                   "centerSubject": args.center_subject}
        if args.check_video_adjustments:
            options["videoQuality"] = {"enabled": True, "brightness": 25, "contrast": 12,
                                       "saturation": -100, "sharpness": 30, "noiseReduction": 30}
        controls.write_text(json.dumps(options), encoding="ascii")
        crop_samples = set()
        backdrop_samples = set()
    @Callback
    def receive(_, sample):
        frame = sample.contents
        row = frame.planes[0] + 100 * frame.strides[0]
        pixel = c.string_at(row + 64 * 4, 3)
        kind = "other"
        if all(abs(a-b) <= 4 for a,b in zip(pixel, (0x2a, 0x25, 0x17))) and (
                not device or c.string_at(frame.planes[0] + 540 * frame.strides[0] + 910 * 4, 3) == bytes((158,169,121))):
            kind = "standby"
        elif device or tracking_fixture or all(abs(a-b) <= 4 for a,b in zip(pixel, (0xdd, 0xdd, 0xdd))):
            kind = "live"
        with lock:
            if kind == "live" and tracking_fixture:
                row = frame.planes[0] + 430 * frame.strides[0]
                crop_samples.add(c.string_at(row + 1050 * 4, 24))
                backdrop_samples.add(pixel)
            if kind == "live" and not device and not tracking_fixture:
                strip = c.string_at(frame.planes[0] + 1040 * frame.strides[0], 1920 * 4)
                markers.add(strip.find(bytes((0xe6, 0xef, 0xdf))))
            counts[kind] += 1
            lock.notify_all()

    api("obs_add_raw_video_callback", None, PTR, Callback, PTR)(None, receive, None)
    stack.callback(api("obs_remove_raw_video_callback", None, Callback, PTR), receive, None)

    def expect(kind, n=8):
        with lock:
            target = counts[kind] + n
            if not lock.wait_for(lambda: counts[kind] >= target, timeout=max(12, n / 15)):
                raise RuntimeError(f"Missing OBS {kind} frames: {counts}")

    def launch():
        if tracking_fixture:
            command = [binary / "camera_input.exe", "--track-image", tracking_fixture, controls, "", channel]
        elif device:
            command = [binary / "camera_input.exe", "--capture", device, channel, "auto", str(os.getpid())]
        else:
            command = [binary / "test_frame_producer.exe", channel]
        process = subprocess.Popen(command, stdout=subprocess.PIPE if tracking_fixture else subprocess.DEVNULL,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        def stop():
            if process.poll() is None:
                process.kill()
            process.wait(timeout=5)
        stack.callback(stop)
        return stop, process

    expect("standby")
    if args.check_flicker or args.check_obs_status:
        verify_candidate_loaded(library)
    if args.check_obs_status:
        expect_obs(True)
    stop, process = launch()
    expect("live")
    stop()
    expect("standby")
    if args.check_obs_status:
        expect_obs(True)
    _, process = launch()
    expect("live")
    started = time.monotonic()
    initial = counts.copy()
    initial_audio_frames = audio["frames"] if audio else 0
    if args.check_flicker:
        for _ in range(4):
            subprocess.run([binary / "virtual_cam_probe.exe", "--hold-slots", channel],
                           creationflags=subprocess.CREATE_NO_WINDOW, capture_output=True, timeout=3, check=True)
            expect("live", 10)
    while time.monotonic() - started < args.seconds:
        expect("live", 15)
    elapsed = time.monotonic() - started
    rate = (counts["live"] - initial["live"]) / elapsed
    if rate < 25 or counts["standby"] != initial["standby"] or counts["other"] != initial["other"] or (not device and not tracking_fixture and len(markers - {-1}) < 3):
        raise RuntimeError(f"Unstable output or stationary pattern: {counts}, {rate:.1f} fps")
    if tracking_fixture:
        report = json.loads(process.stdout.readline())
        if report["zoom"] <= 1.35 or report["cropCenterX"] < 0.57 or len(crop_samples) < 3:
            raise RuntimeError(f"Expected an off-center crop and changing output pixels: {report}")
        if args.center_subject:
            person = next(box for box in report["boxes"] if box["current"])
            if abs(report["cropCenterY"] - person["sourceY"]) >= 0.015:
                raise RuntimeError(f"Expected the subject at the vertical center of the crop: {report}")
        if args.check_video_adjustments:
            tested = [sample[shift:shift+3] for sample in crop_samples for shift in range(0,len(sample),4)]
            if any(max(pixel)-min(pixel)>2 for pixel in tested) or not any(124<=sample[0]<=132 for sample in backdrop_samples):
                raise RuntimeError("OBS pixels did not reflect the expected grayscale and brightness adjustments.")
            print("OBS received the grayscale and brightness adjustments.", flush=True)
        print(json.dumps({"tracking": report["trackingStatus"], "zoom": report["zoom"],
                          "cropCenterX": report["cropCenterX"], "cropCenterY": report["cropCenterY"],
                          "uniquePixelSamples": len(crop_samples)}), flush=True)
    if audio:
        frames = audio["frames"] - initial_audio_frames
        if frames < 40000 * elapsed:
            raise RuntimeError(f"OBS received insufficient audio while the video was live: {frames} frames")
        print(json.dumps({"obsAudioDevice": args.audio_name, "sampleFrames": frames,
                          "framesPerSecond": round(frames / elapsed), "peak": round(audio["peak"], 6)}), flush=True)
    print(json.dumps({"obs": version, "source": CAMERA, "liveSeconds": round(elapsed, 2),
                      "observedFps": round(rate, 2), "markerPositions": len(markers - {-1}),
                      "standbyWhileLive": counts["standby"] - initial["standby"], **counts}), flush=True)
    if args.check_obs_status:
        expect_obs(True)
        source_lifetime.close()
        disconnected = expect_obs(False)
        if process.poll() is not None:
            raise RuntimeError("The video publisher stopped during the OBS disconnect test")
        print(json.dumps({"obsStatus": "disconnected", "secondsAfterSourceClosed": round(disconnected, 2)}), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--obs", type=Path, default=Path(os.environ["ProgramFiles"]) / "obs-studio")
    parser.add_argument("--bin", type=Path, default=Path("out/build/bin"))
    parser.add_argument("--seconds", type=int, default=5)
    parser.add_argument("--physical-name", help="Open exactly this physical camera and check composited frames without saving images")
    parser.add_argument("--audio-name", help="Open this exact OBS Audio Input Capture device and report sample count and peak")
    parser.add_argument("--tracking-fixture", type=lambda s: Path(s).resolve(),
                        help="Test detection and the OBS feed with the off-center synthetic validation image")
    parser.add_argument("--center-subject", action="store_true", help="Check vertical centering with the tracking fixture")
    parser.add_argument("--check-video-adjustments", action="store_true",
                        help="With the tracking fixture, check the adjusted pixels received by OBS")
    parser.add_argument("--temporary-registration", action="store_true")
    parser.add_argument("--check-flicker", action="store_true",
                        help="Use the candidate DLL and check for standby flashes under repeated frame-slot contention")
    parser.add_argument("--check-obs-status", action="store_true",
                        help="Check live source activity before opening and after closing the candidate camera in OBS")
    args = parser.parse_args()
    if args.check_video_adjustments and not args.tracking_fixture:
        parser.error("--check-video-adjustments requires --tracking-fixture")
    with ExitStack() as resources:
        test(args, resources)
