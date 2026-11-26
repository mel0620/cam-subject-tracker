"""Record a test pattern, publisher crash, and restart in a disposable OBS 33 desktop profile.

Requires an already registered camera, x64 OBS 33, ffmpeg on PATH and an interactive
Windows session. The profile has one virtual video input and no audio inputs.
"""
import argparse
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import uuid


def wait_for(description, condition, seconds):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if condition():
            return
        time.sleep(0.2)
    raise RuntimeError(f"Timed out waiting for {description}")


def close_window(process):
    user = c.windll.user32
    enum_type = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
    @enum_type
    def inspect(hwnd, _):
        pid = w.DWORD()
        user.GetWindowThreadProcessId(hwnd, c.byref(pid))
        if pid.value == process.pid:
            title = c.create_unicode_buffer(512)
            user.GetWindowTextW(hwnd, title, len(title))
            if title.value.startswith("OBS "):
                user.PostMessageW(hwnd, 0x0010, 0, 0)
        return True
    user.EnumWindows(inspect, 0)


def run(args):
    root = Path(tempfile.mkdtemp(prefix="obs-desktop-", dir=Path("out").resolve()))
    rec = root / "recording"
    conf = root / "config/obs-studio"
    profile = conf / "basic/profiles/Camera"
    scenes = conf / "basic/scenes"
    for directory in (rec, profile, scenes):
        directory.mkdir(parents=True)
    print(f"Isolated OBS recording and logs: {root}", flush=True)
    # OBS 33 requires its complete built-in module catalog at startup. The
    # disposable scene selects only the synthetic video input.
    for part in ("bin", "data", "core"):
        shutil.copytree(args.obs / part, root / part, ignore=shutil.ignore_patterns("*.pdb"))
    (root / "portable_mode.txt").touch()
    (conf / "user.ini").write_text("[General]\nFirstRun=true\nConfirmOnExit=false\nEnableAutoUpdates=false\n"
                                   "[Basic]\nProfile=Camera\nProfileDir=Camera\nSceneCollection=Camera\nSceneCollectionFile=Camera\n"
                                   "[BasicWindow]\nWarnBeforeStoppingRecord=false\n", encoding="utf-8")
    (profile / "basic.ini").write_text(
        "[General]\nName=Camera\n[Video]\nBaseCX=1920\nBaseCY=1080\nOutputCX=1920\nOutputCY=1080\nFPSCommon=30\n"
        "[Output]\nMode=Simple\n[SimpleOutput]\nRecEncoder=x264\nRecQuality=Small\nRecFormat2=mkv\n"
        f"FilePath={rec.as_posix()}\n", encoding="utf-8")
    camera = {"name": "Test feed", "id": "dshow_input", "versioned_id": "dshow_input",
              "uuid": str(uuid.uuid4()), "settings": {"video_device_id": "Cam Subject Tracker Camera:"}}
    scene = {"name": "Camera", "id": "scene", "versioned_id": "scene", "uuid": str(uuid.uuid4()),
             "settings": {"items": [{"name": camera["name"], "source_uuid": camera["uuid"], "visible": True,
                                     "id": 1, "scale": {"x": 1.0, "y": 1.0}, "align": 5}]}}
    (scenes / "Camera.json").write_text(json.dumps({"name": "Camera", "current_scene": "Camera",
        "current_program_scene": "Camera", "scene_order": [{"name": "Camera"}], "sources": [camera, scene]}), encoding="utf-8")
    channel = f"DesktopAcceptance.{os.getpid()}"
    env = dict(os.environ, CST_PROBE_CHANNEL=channel)
    hidden = subprocess.STARTUPINFO()
    hidden.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    hidden.wShowWindow = 0
    def publish():
        return subprocess.Popen([args.bin.resolve() / "test_frame_producer.exe", channel],
                                creationflags=subprocess.CREATE_NO_WINDOW)
    def discard(process):
        if process and process.poll() is None:
            process.kill()
            process.wait(10)
    child = publish()
    obs = None
    try:
        obs = subprocess.Popen([root / "bin/64bit/obs64.exe", "--portable", "--multi", "--disable-updater",
                                "--disable-shutdown-check", "--profile", "Camera", "--collection", "Camera",
                                "--scene", "Camera", "--startrecording"], cwd=root / "bin/64bit", env=env, startupinfo=hidden)
        wait_for("OBS recording", lambda: any(rec.glob("*.mkv")), 45)
        time.sleep(3)
        discard(child)
        time.sleep(4)
        child = publish()
        time.sleep(3)
        close_window(obs)
        obs.wait(18)
        if obs.returncode:
            raise RuntimeError(f"OBS exited with {obs.returncode}")
    finally:
        discard(child)
        discard(obs)
    video, = rec.glob("*.mkv")
    rgb = subprocess.check_output(["ffmpeg", "-v", "error", "-i", video, "-an", "-vf",
        "fps=5,crop=2:2:64:100,scale=1:1,format=rgb24", "-f", "rawvideo", "-"])
    phases = []
    for i in range(0, len(rgb), 3):
        p = rgb[i:i+3]
        kind = next((label for label, target in [("live", (221, 221, 221)), ("standby", (23, 37, 42))]
                     if all(abs(a-b) <= 12 for a,b in zip(p, target))), "other")
        if not phases or phases[-1][0] != kind:
            phases.append([kind, 0])
        phases[-1][1] += 1
    distinct = [name for name, length in phases if length >= 5]
    if not any(distinct[i:i+3] == ["live", "standby", "live"] for i in range(len(distinct))):
        raise RuntimeError(f"Recording did not show live / standby / live: {phases}")
    print(json.dumps({"recording": str(video), "phaseSamplesAt5fps": phases}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--obs", type=Path, default=Path(os.environ["ProgramFiles"]) / "obs-studio")
    parser.add_argument("--bin", type=Path, default=Path("out/build/bin"))
    run(parser.parse_args())
