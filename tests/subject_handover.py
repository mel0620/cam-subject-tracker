"""Check that a locked subject is recognized by a replacement worker, without writing appearance data to disk."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile


class Worker:
    def __init__(self, binary, fixture, folder, state, views):
        self.controls = Path(folder) / "controls.json"
        self.state = {"enabled": True, "revision": 0, "picking": True, "zoom": 1.65, **state}
        self.update()
        self.process = subprocess.Popen(
            [binary / "camera_input.exe", "--pick-image", fixture, self.controls, "", "", "--views"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8")
        self.process.stdin.write(json.dumps(views) + "\n")
        self.process.stdin.close()

    def update(self, **changes):
        self.state.update(changes)
        self.state["revision"] += 1
        text = json.dumps(self.state)
        assert "lockViews" not in text
        pending = self.controls.with_suffix(".pending")
        pending.write_text(text, encoding="utf-8")
        pending.replace(self.controls)

    def wait_for(self, condition):
        for line in self.process.stdout:
            report = json.loads(line)
            if report.get("trackingError"):
                raise RuntimeError(report["trackingError"])
            if condition(report):
                return report
        raise RuntimeError("Expected tracking state timed out")


def center(box):
    return box["x"] + box["w"] / 2


def check_handover(binary, fixture):
    with tempfile.TemporaryDirectory(dir=Path("out").resolve()) as folder:
        first = Worker(binary, fixture, folder, {"selection": 0}, [])
        try:
            people = first.wait_for(lambda r: len(r["boxes"]) >= 2)["boxes"]
            chosen = max(people, key=center)
            first.update(selection=1, personFrame=chosen["personFrame"], personIndex=chosen["personIndex"])
            locked = first.wait_for(lambda r: r["subjectLocked"] and r.get("lockViews"))
        finally:
            first.process.kill()

        # The old clothing colors are useless here, so only the views can identify the subject.
        lock = locked["lockReference"]
        lock["colors"] = [1.0] + [0.0] * 63
        restored = {"selection": 1, "personFrame": -1, "personIndex": -1, "restoreLock": lock}
        second = Worker(binary, fixture, folder, restored, locked["lockViews"])
        try:
            found = second.wait_for(lambda r: any(box["current"] for box in r["boxes"]))
            current = next(box for box in found["boxes"] if box["current"])
            assert found["subjectLocked"] and abs(center(current) - center(chosen)) < 0.05
        finally:
            second.process.kill()
        print(f"The replacement worker recognized the locked subject from {len(locked['lockViews'])} view(s).")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--bin", type=Path, default=Path("out/build/bin"))
    options = parser.parse_args()
    check_handover(options.bin.resolve(), options.fixture.resolve())
