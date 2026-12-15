"""Check the exact Studio-delivered AMOB in Studio live MotionView on native backends."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

import test_vector_release as release


def measure(path):
    rows, stride = release.bmp(path)
    result = []
    for y in range(120, 530):
        for x in range(300, 980):
            b, g, r = rows[y][x*stride:x*stride+3]
            if abs(r-34) <= 7 and abs(g-85) <= 7 and abs(b-170) <= 7:
                result.append((x, y))
    result.sort()
    if len(result) < 80:
        raise AssertionError(f"Missing idle instances in {path}: {len(result)} exact core pixels")
    split = max(range(1, len(result)), key=lambda i: result[i][0] - result[i-1][0])
    if result[split][0] - result[split-1][0] < 8:
        raise AssertionError(f"Idle instances are not separated in {path}")
    samples = []
    for points in (result[:split], result[split:]):
        if len(points) < 35:
            raise AssertionError(f"Missing second idle instance in {path}")
        samples.append({"pixel_count": len(points),
                        "bounds": [min(p[0] for p in points), min(p[1] for p in points),
                                   max(p[0] for p in points), max(p[1] for p in points)]})
    if abs(samples[0]["bounds"][1] - samples[1]["bounds"][1]) > 2:
        raise AssertionError(f"Unaligned instances in {path}: {samples}")
    first, second = samples[0]["bounds"], samples[1]["bounds"]
    scale = (second[0] - first[0]) / 104.0
    def rgb(x, y):
        b, g, r = rows[y][x*stride:x*stride+3]
        return [r, g, b]
    for sample in samples:
        left, top, right, bottom = sample["bounds"]
        if not 45 <= (right-left+1)/scale <= 60:
            raise AssertionError(f"Unexpected clipped width for delivered instance: {sample}")
        y = round(top + 24*scale)
        inside = rgb(round(left + 24*scale), y)
        outside = rgb(round(left + 64*scale), y)
        if any(abs(v-r) > 7 for v,r in zip(inside,(34,85,170))):
            raise AssertionError(f"Idle anchor was not blue: {inside}")
        if all(abs(v-r) <= 16 for v,r in zip(outside,(34,85,170))):
            raise AssertionError(f"Hard mask leaked at local x=64: {outside}")
        sample["texture_center_rgb"] = rgb(round(left + 62*scale), round(top + 6*scale))
        sample["inside_rgb"] = inside
        sample["beyond_hard_clip_rgb"] = outside
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--asset", type=Path, required=True)
    parser.add_argument("--driver", type=Path, required=True)
    parser.add_argument("--backends", nargs="+", choices=release.BACKEND, default=list(release.BACKEND))
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    studio = Path(__file__).resolve().parents[1]
    driver = args.driver.resolve()
    binary = args.asset.read_bytes()
    if binary[:4] != b"AMOB":
        raise SystemExit("Expected Studio-authored AMOB")
    digest = hashlib.sha256(binary).hexdigest()
    run_dir = Path(tempfile.mkdtemp(prefix="aerostudio-delivery-"))
    report = {"asset_sha256": digest, "backends": {}}
    print(run_dir, flush=True)
    for key in args.backends:
        project = run_dir / key
        release.path_project(studio / "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project)
        target = project / "Motion/Beacon.amob"
        target.parent.mkdir(exist_ok=True)
        shutil.copyfile(args.asset, target)
        textures = args.asset.resolve().parent / "textures"
        if textures.is_dir():
            shutil.copytree(textures, project / "textures", dirs_exist_ok=True)
        if target.read_bytes() != binary:
            raise AssertionError("Staged asset bytes changed")
        request = run_dir / f"{key}-actions.json"
        request.write_text(json.dumps([
            {"action": "open_asset", "path": "ui/Hud.xaml"},
            release.command("xaml_set_preview_mode", extras={"enabled": True}),
            {"action": "step_frames", "count": 8, "dt": 0.016},
            release.capture("delivery.bmp")
        ]), encoding="utf-8")
        state = run_dir / f"{key}-state.json"
        proc = subprocess.run([str(driver), "--project", str(project), "--script", str(request),
                               "--out", str(state), "--studio-root", str(studio), "--rhi-backend", key,
                               "--lang", "en", "--theme", "DarkSlate", "--width", str(release.WIDTH),
                               "--height", str(release.HEIGHT)], cwd=driver.parent, capture_output=True,
                              timeout=120, env=dict(os.environ, AERO_TRACE="1", AERO_FORCE_FULL_HEADLESS_HUD="1"))
        log = proc.stderr.decode("utf-8", "replace")
        (run_dir / f"{key}-stderr.log").write_text(log, encoding="utf-8")
        try:
            if proc.returncode or not json.loads(state.read_text(encoding="utf-8-sig")).get("ok"):
                raise AssertionError(f"Studio preview driver failed ({proc.returncode})")
            inner = release.PREVIEW_NATIVE.findall(log)
            matching = [item for item in inner if item[0].lower().replace(" ", "") in release.BACKEND[key]]
            if not matching or (key == "gl" and (not release.GL_RESTORE.findall(log) or "0" in release.GL_RESTORE.findall(log))):
                raise AssertionError(f"Native backend not verified: {inner}")
            report["backends"][key] = {"status": "pass", "native": matching,
                                        "idle_instances": measure(project / "delivery.bmp")}
        except (AssertionError, OSError, ValueError) as exc:
            report["backends"][key] = {"status": "fail", "reason": str(exc)}
    (run_dir / "report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if all(item["status"] == "pass" for item in report["backends"].values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
