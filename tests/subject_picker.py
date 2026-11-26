"""Drive the real detector and selection control protocol with a two-person image."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile


def check_picker(binary, fixture):
    with tempfile.TemporaryDirectory(dir=Path("out").resolve()) as path:
        controls = Path(path) / "controls.json"
        state = {"enabled": True, "revision": 0, "selection": 0, "picking": True, "zoom": 1.65}

        def update(**changes):
            state.update(changes)
            state["revision"] += 1
            next_file = controls.with_suffix(".pending")
            next_file.write_text(json.dumps(state), encoding="utf-8")
            next_file.replace(controls)

        update()
        with subprocess.Popen([binary / "camera_input.exe", "--pick-image", fixture, controls],
                              stdout=subprocess.PIPE, text=True, encoding="utf-8") as picker:
            def wait_for(condition):
                for line in picker.stdout:
                    report = json.loads(line)
                    if report.get("trackingError"):
                        raise RuntimeError(report["trackingError"])
                    if condition(report):
                        return report
                raise RuntimeError("Expected picker state timed out")

            try:
                def split_subjects(report):
                    centers = [box["x"] + box["w"]/2 for box in report["boxes"]]
                    return centers and min(centers) < 0.42 and max(centers) > 0.6

                listing = wait_for(lambda report: report["picking"] and split_subjects(report))
                assert not listing["subjectLocked"] and listing["zoom"] == 1.0
                right = max(listing["boxes"], key=lambda box: box["x"])
                update(selection=1, personFrame=right["personFrame"], personIndex=right["personIndex"])
                locked = wait_for(lambda r: r["selectionAccepted"] and r["subjectLocked"] and r["zoom"] > 1.35)
                assert locked["picking"] and split_subjects(locked) and locked["cropCenterX"] > 0.55

                update(picking=False)
                output = wait_for(lambda r: not r["picking"] and r["subjectLocked"])
                assert output["zoom"] > 1.35 and output["cropCenterX"] > 0.55

                update(selection=2, picking=True, personFrame=-1, personIndex=-1)
                released = wait_for(lambda r: r["selection"] == 2 and not r["subjectLocked"] and r["zoom"] < 1.01)
                assert split_subjects(released)
                print("Selected the right-hand subject, held the program crop while the picker showed both people, and unlocked.")
            finally:
                picker.kill()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--bin", type=Path, default=Path("out/build/bin"))
    args = parser.parse_args()
    check_picker(args.bin.resolve(), args.fixture.resolve())
