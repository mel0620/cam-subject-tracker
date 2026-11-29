"""Exercise zone, hold, presets, and lock recovery with the real detector."""
import argparse
from contextlib import contextmanager
import json
from pathlib import Path
import subprocess
import tempfile


@contextmanager
def controller(binary, fixture, controls):
    with subprocess.Popen([binary, "--pick-image", fixture, controls],
                          stdout=subprocess.PIPE, text=True, encoding="utf-8") as worker:
        def wait_for(predicate):
            for line in worker.stdout:
                report = json.loads(line)
                if report.get("error") or report.get("trackingError"):
                    raise RuntimeError(report)
                if predicate(report):
                    return report
            raise RuntimeError("The expected director state did not arrive.")

        try:
            yield wait_for
        finally:
            worker.kill()


def check(binary, fixture):
    left_stage = [0, 0, 0.48, 1]
    right_stage = [0.51, 0, 0.49, 1]
    with tempfile.TemporaryDirectory(dir=Path("out").resolve()) as temp:
        controls = Path(temp) / "control.json"
        state = {"enabled": True, "revision": 0, "selection": 0, "picking": True,
                 "zoom": 1.65, "stageZone": left_stage}

        def update(**changes):
            state.update(changes)
            state["revision"] += 1
            pending = controls.with_suffix(".pending")
            pending.write_text(json.dumps(state), encoding="utf-8")
            pending.replace(controls)

        update()
        with controller(binary, fixture, controls) as wait_for:
            listing = wait_for(lambda r: r["picking"] and len(r["boxes"]) == 1 and r["zoom"] > 1.3)
            box = listing["boxes"][0]
            if box["x"] + box["w"] / 2 >= 0.48:
                raise RuntimeError("The zone admitted a person outside its bounds.")
            update(selection=1, personFrame=box["personFrame"], personIndex=box["personIndex"])
            locked = wait_for(lambda r: r["subjectLocked"] and r["selectionAccepted"] and "lockReference" in r)
            update(shotMode="hold", shotCrop=locked["programCrop"], stageZone=right_stage)
            changed_zone = wait_for(lambda r: r["boxes"] and r["boxes"][0]["x"] > 0.5)
            held = changed_zone["programCrop"]
            for _ in range(10):
                if wait_for(lambda r: True)["programCrop"] != held:
                    raise RuntimeError("The held crop changed.")
            update(shotMode="preset", shotCrop=[0, 0, 1, 1])
            wait_for(lambda r: r["zoom"] < 1.02)

        # The new worker starts wide and can reacquire the original person.
        update(shotMode="", stageZone=left_stage, selection=2, personFrame=-1, personIndex=-1,
               restoreLock=locked["lockReference"])
        with controller(binary, fixture, controls) as wait_for:
            first = wait_for(lambda r: r["subjectLocked"])
            if first["zoom"] != 1.0:
                raise RuntimeError("The new session cropped before confirming its subject.")
            reacquired = wait_for(lambda r: r["subjectLocked"] and r["trackingStatus"] == "Subject locked"
                                             and r["zoom"] > 1.3)
            if reacquired["cropCenterX"] >= 0.5:
                raise RuntimeError("The new session locked onto the wrong side of the stage.")
            update(enabled=False)
            transition = wait_for(lambda r: r["trackingStatus"] == "Returning to wide")
            if not 1.08 < transition["zoom"] < 1.7:
                raise RuntimeError("Disabling tracking jumped to the wide shot.")
            wait_for(lambda r: r["trackingStatus"] == "Wide shot" and r["zoom"] < 1.001)
    print("Stage zone, hold, preset recall, subject recovery, and smooth tracking-off transition passed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("--bin", type=Path, default=Path("out/build/bin"))
    args = parser.parse_args()
    check(args.bin.resolve() / "camera_input.exe", args.fixture.resolve())
