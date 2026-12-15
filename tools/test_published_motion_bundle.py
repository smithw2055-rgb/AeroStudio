"""Run the native viewer against an isolated copy of a Studio-published bundle."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import tempfile

SAMPLES = [((48,48),(34,85,170,255)), ((152,48),(34,85,170,255)),
           ((86,30),(255,255,255,255)), ((190,30),(255,255,255,255))]
PROBE = re.compile(r"AERO_PROBE (\d+),(\d+) (\d+),(\d+),(\d+),(\d+)")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bundle", required=True, type=Path)
    p.add_argument("--viewer", required=True, type=Path)
    p.add_argument("--report", type=Path)
    p.add_argument("--require-font", action="store_true")
    args = p.parse_args()
    source = args.bundle.resolve(strict=True)
    work = Path(tempfile.mkdtemp(prefix="aerostudio-published-"))
    print(work, flush=True)
    moved = work / "Relocated bundle"
    runner = work / "Runtime"
    cwd = work / "Unrelated cwd"
    runner.mkdir()
    cwd.mkdir()
    shutil.copytree(source, moved)
    manifest = json.loads((moved / "motion-bundle.json").read_text(encoding="utf-8-sig"))
    if manifest.get("format") != "aerostudio-motion-bundle" or manifest.get("version") != 1:
        raise AssertionError(f"Unexpected manifest: {manifest}")
    def local(text):
        path = PurePosixPath(text)
        if path.is_absolute() or ".." in path.parts or "\\" in text or ":" in text:
            raise AssertionError(f"Nonportable published path: {text}")
        return path
    entry = local(manifest["entry"])
    binary = (moved / entry).read_bytes()
    if binary[:4] != b"AMOB":
        raise AssertionError("Published entry is not AMOB")
    assets = [(local(a["path"]), a["kind"], a["bytes"]) for a in manifest["assets"]]
    for rel, kind, count in assets:
        if (moved / rel).stat().st_size != count:
            raise AssertionError(f"Incorrect manifest dependency size: {rel}")
    allowed = {entry.as_posix(), "motion-bundle.json", *(rel.as_posix() for rel, _, _ in assets)}
    actual = {f.relative_to(moved).as_posix() for f in moved.rglob("*") if f.is_file()}
    if actual != allowed:
        raise AssertionError(f"Unexpected published files: {actual ^ allowed}")
    if not any(k == "image" for _,k,_ in assets):
        raise AssertionError("No published texture")
    font_family = "Motion Delivery CJK Fixture"
    if args.require_font:
        entries = [a for a in manifest["assets"]
                   if a["kind"] == "font" and font_family in a.get("families", [])]
        if len(entries) != 1 or entries[0]["path"] != "fonts/MotionDeliveryCjk.ttf":
            raise AssertionError("The bundle must contain its explicit CJK test font")
        if not any(k == "license" and p.name == "CC0-MotionDeliveryCjk.txt" for p,k,_ in assets):
            raise AssertionError("The published CJK fixture is missing its license")
    viewer = runner / "aero-viewer.exe"
    shutil.copyfile(args.viewer, viewer)
    stdlib = runner / "aerogui_stdlib.dll"
    shutil.copyfile(args.viewer.parent / stdlib.name, stdlib)
    windows = Path(os.environ["SystemRoot"])
    env = dict(os.environ, PATH=os.pathsep.join((str(runner), str(windows / "System32"), str(windows))))
    def run(backend, bundle, flags=()):
        proc = subprocess.run([str(viewer), "--motion-bundle", str(bundle), "--no-cache", "--headless",
                               "--backend", backend, "--width", "240", "--height", "120",
                               "--frames", "3", "--stdlib-dll", str(stdlib), *flags], cwd=cwd,
                              env=env, capture_output=True, encoding="utf-8", errors="replace", timeout=90)
        return proc.returncode, proc.stdout + "\n" + proc.stderr
    report = {"asset_sha256": hashlib.sha256(binary).hexdigest(), "manifest": manifest,
              "runtime_files": sorted(p.name for p in runner.iterdir()), "backends": {}, "negative": {}}
    def label_pixels(path):
        header = b"P6\n240 120\n255\n"
        raw = path.read_bytes()
        if not raw.startswith(header) or len(raw) != len(header)+240*120*3:
            raise AssertionError(f"Invalid final framebuffer: {path}")
        def pixel(x, y):
            i = len(header)+3*(240*y+x)
            return tuple(raw[i:i+3])
        bg = pixel(4, 48)
        for x in (88,192):
            if pixel(x,48) != bg:
                raise AssertionError(f"Hard mask leaked at {x},48")
        counts = []
        for left in (24,128):
            glyphs = [
                sum(24 <= r <= 40 and g < 72 and b < 142
                    for y in range(59,72) for x in range(left+start,left+stop)
                    for r,g,b in (pixel(x,y),))
                for start,stop in ((10,22), (22,34))
            ]
            if min(glyphs) < 4:
                raise AssertionError(f"Missing a rendered CJK glyph in instance at {left}: {glyphs}")
            counts.append(glyphs)
        return counts

    pressed = (255, 136, 68, 255)
    hover = (17, 170, 102, 255)
    idle = (34, 85, 170, 255)
    commands, expected = [], []
    def sample(coord, rgba):
        commands.extend(("--probe", f"{coord[0]},{coord[1]}"))
        expected.append((*coord, *rgba))
    def pointer(kind, point):
        commands.extend(("--pointer", f"{kind},{point[0]},{point[1]}"))
    def pair(left, right):
        sample((48,48), left)
        sample((152,48), right)
    for coord, rgba in SAMPLES:
        sample(coord, rgba)
    sample((115,100), (80,80,80,255))
    commands.extend(("--motion-number", "Animation,Progress,0.75"))
    sample((115,100), (68,204,255,255))
    left, right, blank = (48,48), (152,48), (8,8)
    pointer("move", left)
    pair(hover, idle)
    pointer("down", left)
    pair(pressed, idle)
    pointer("move", right)
    pair(pressed, hover)
    pointer("up", right)
    pointer("move", right)
    pair(idle, hover)
    pointer("move", blank)
    pair(idle, idle)

    for backend in ("sw", "d3d11", "gl"):

        ppm = work / f"{backend}.ppm"
        code, log = run(backend, moved, [*commands, "--out", str(ppm)])
        (work / f"{backend}.log").write_text(log, encoding="utf-8")
        values = [tuple(map(int, m)) for m in PROBE.findall(log)]
        if code or values != expected:
            raise AssertionError(f"{backend} native relocated probes returned {code}: {values}; see {work}")
        report["backends"][backend] = {"samples": values, "label_pixels": label_pixels(ppm)}
    for kind in ("image", "font"):
        rel = next((path for path,k,_ in assets if k == kind), None)
        if rel is None:
            continue
        broken = work / f"Missing {kind}"
        shutil.copytree(moved, broken)
        (broken / rel).unlink()
        code, log = run("sw", broken)
        (work / f"missing-{kind}.log").write_text(log, encoding="utf-8")
        if code == 0 or rel.name.lower() not in log.lower():
            raise AssertionError(f"Missing {kind} not rejected with named diagnostic: {rel}; see {work}")
        report["negative"][kind] = {"path": rel.as_posix(), "status": code}
    for report_key, changed, expected_message in (
            ("schema-version", {"version": 2}, "version"),
            ("amob-version", {"amobVersion": 65535}, "version"),
            ("font-manifest-coverage", {"assets": [a for a in manifest["assets"] if a["kind"] != "font"]},
             font_family)):
        broken = work / report_key
        shutil.copytree(moved, broken)
        (broken / "motion-bundle.json").write_text(
            json.dumps({**manifest, **changed}), encoding="utf-8")
        code, log = run("sw", broken)
        (work / f"{report_key}.log").write_text(log, encoding="utf-8")
        if code == 0 or expected_message.lower() not in log.lower():
            raise AssertionError(f"Invalid {report_key} accepted or unclear diagnostic; see {work}")
        report["negative"][report_key] = {"status": code}
    data = json.dumps(report, indent=2)
    (work / "report.json").write_text(data, encoding="utf-8")
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(data, encoding="utf-8")
    print(data)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
