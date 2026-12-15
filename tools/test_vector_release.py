#!/usr/bin/env python3
"""Exercise vector release through the installed Studio shell using the E2E driver.

This separates a backend request from a verified framebuffer capture. Software
may intentionally use the render-tree fallback; GPU tests cannot claim it.
Outputs and copied project remain in a fresh run directory for inspection.
"""
import argparse
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import xml.etree.ElementTree as ET

WIDTH, HEIGHT = 1280, 800
TRACE = re.compile(r"RenderHeadlessRgba\((\d+)x(\d+), usedCap=(\d)\)")
PREVIEW_TRACE = re.compile(r"XamlPreviewBackend=([\w -]+)")
PREVIEW_NATIVE = re.compile(r"XamlPreviewNativeReadback=([\w -]+)\s+\((\d+)x(\d+)\)")
GL_RESTORE = re.compile(r"XamlPreviewGlContextRestored=([01])")
BACKEND = {"sw": ("sw", "software"), "d3d11": ("d3d11", "direct3d11"),
           "gl": ("gl", "opengl", "opengl33")}


def command(command_name, asset=None, extras=None, value=None):
    item = {"action": "execute_command", "command": command_name}
    if asset is not None:
        item["asset_path"] = str(asset).replace("\\", "/")
    if extras or value is not None:
        item["payload"] = {"extras": extras or {}}
    if value is not None:
        item["float_val"] = value
        item["payload"]["floatVal"] = value
    return item


def capture(path):
    return {"action": "capture_bmp", "out_path": path, "width": WIDTH, "height": HEIGHT}


def path_project(src, dest):
    shutil.copytree(src, dest)
    svg = dest / "Beacon.svg"
    imported = dest / "Motion/Beacon.amob"
    if imported.exists():
        raise AssertionError("Fixture contains generated imports")
    hud = dest / "ui/Hud.xaml"
    xaml = hud.read_text(encoding="utf-8-sig")
    if 'Source="animations/Orb.amob"' not in xaml:
        raise AssertionError("UI fixture MotionView source changed")
    hud.write_text(xaml.replace('Source="animations/Orb.amob"', 'Source="Motion/Beacon.amob"'), encoding="utf-8")
    return svg


def bmp(path):
    data = path.read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    w, h, planes, bpp, compression = struct.unpack_from("<iiHHI", data, 18)
    if data[:2] != b"BM" or w != WIDTH or abs(h) != HEIGHT or planes != 1 or bpp not in (24, 32) or compression:
        raise AssertionError(f"Unexpected BMP encoding: {path}")
    stride = ((w * bpp + 31) // 32) * 4
    if offset + stride * abs(h) > len(data):
        raise AssertionError(f"Truncated BMP: {path}")
    rows = []
    for y in range(abs(h)):
        base = offset + stride * (y if h < 0 else abs(h) - y - 1)
        rows.append(data[base:base + w * (bpp // 8)])
    return rows, bpp // 8


def fixture_pixels(path):
    rows, pixel = bmp(path)
    # Keep the chromatic core of the chartreuse synthetic asset; this excludes
    # most workbench chrome and ignores antialiased fringe differences.
    result = {}
    # Crop to the fixture's center document-stage interior, below its toolbar.
    # Global play indicators and status glyphs can also be chartreuse.
    for y in range(120, 520):
        row = rows[y]
        for x in range(300, 980):
            b, g, r = row[x * pixel:x * pixel + 3]
            if g >= 160 and g - b >= 75 and g - r >= 50:
                result[(x, y)] = (r, g, b)
    if len(result) < 120:
        raise AssertionError(f"Missing chartreuse artwork in {path} (only {len(result)} pixels)")
    return result


def equivalent(a, b):
    common = a.keys() & b.keys()
    all_keys = a.keys() | b.keys()
    overlap = len(common) / len(all_keys)
    avg = sum(sum(abs(x - y) for x, y in zip(a[key], b[key])) for key in common) / max(1, len(common) * 3)
    if overlap < 0.92 or avg > 4.0:
        raise AssertionError(f"Framebuffer differ: chromatic overlap={overlap:.3f} mean RGB delta={avg:.3f}")
    return {"core_mask_overlap": round(overlap, 5), "mean_RGB_delta": round(avg, 5)}


def check_soft_mask(path, fixture="masked"):
    # Two cyan calibration circles flank the strip at (18,132) and
    # (222,132) in SVG coordinates. Infer the actual viewport transform
    # from the render rather than hard-coding Studio DPI or pane geometry.
    rows, pitch = bmp(path)
    markers = []
    for y in range(120, 520):
        row = rows[y]
        for x in range(300, 980):
            b, g, r = row[x*pitch:x*pitch+3]
            if b >= 210 and g >= 190 and r <= 24:
                markers.append((x, y))
    if len(markers) < 8:
        raise AssertionError(f"Missing soft-mask calibration markers in {path}")
    markers.sort()
    # Split by the horizontal gap rather than equal pixel counts. At a
    # fractional scale or translation, the two circles can have different
    # numbers of cyan pixels; one misplaced pixel skews the fitted scale.
    split = max(range(1, len(markers)), key=lambda i: markers[i][0] - markers[i - 1][0])
    left, right = markers[:split], markers[split:]
    mean_x = lambda points: sum(x for x, _ in points) / len(points)
    left_x, right_x = mean_x(left), mean_x(right)
    if right_x - left_x < 40:
        raise AssertionError(f"Collapsed calibration markers in {path}")
    y = round(sum(y for _, y in markers) / len(markers))
    def color(local_x):
        x = round(left_x + (right_x - left_x) * ((local_x - 18) / 204))
        region = [rows[q][p*pitch:p*pitch+3] for q in range(y-1,y+2) for p in range(x-1,x+2)]
        return [round(sum(rgb[2-i] for rgb in region) / len(region)) for i in range(3)]
    kept, outside, clipped = color(130), color(70), color(165)
    if fixture != "masked":
        # Layers: 25%-alpha white, then a transparent-to-80% white gradient
        # from x=105 to 170. Source-over alpha is 0.25 + 0.75 * gradient.
        samples = {x: color(x) for x in (115, 130, 145)}
        for x, actual in samples.items():
            start = 120 if fixture in ("contour-mask", "nested-mask", "recursive-mask") else 105
            strength = 0.25 + 0.75 * 0.8 * max(0, x - start) / (170 - start)
            if fixture == "nested-mask":
                strength *= 0.5
            elif fixture == "recursive-mask":
                strength = 0.25 + (strength - 0.25) * 0.5
            expected = [round(b + strength * (a - b)) for a, b in
                        zip((250, 32, 255), (20, 36, 49))]
            if any(abs(v - reference) > 13 for v, reference in zip(actual, expected)):
                raise AssertionError(f"Layered gradient mask mismatch in {path} at x={x}: {actual}, expected {expected}")
        if not samples[145][0] - samples[115][0] > (23 if fixture in ("nested-mask", "recursive-mask") else 45):
            raise AssertionError(f"Gradient mask missing expected spatial alpha ramp in {path}: {samples}")
    elif not (112 <= kept[0] <= 157 and 24 <= kept[1] <= 50 and 125 <= kept[2] <= 179):
        raise AssertionError(f"Expected half-alpha mask interior in {path}; got {kept}")
    if any(p[0] >= 60 or p[2] >= 95 for p in (outside, clipped)):
        raise AssertionError(f"Masked artwork leaked outside alpha/clip boundary in {path}: {outside}, {clipped}")
    result = {"interior": kept, "outside_alpha": outside, "outside_clip": clipped}
    if fixture != "masked":
        result["gradient_samples"] = samples
    return result


def hashes(project, fixture):
    imported = (project / "Motion/Beacon.amob").read_bytes()
    if imported[:4] != b"AMOB":
        raise AssertionError("SVG did not import into an AMOB")
    svg_path = project / "Beacon-export.svg"
    svg = ET.parse(svg_path).getroot()
    svg_tags = collections.Counter(elem.tag.rsplit("}", 1)[-1] for elem in svg.iter())
    if not svg_tags["linearGradient"] or not svg_tags["path"] or "@keyframes" not in svg_path.read_text(encoding="utf-8-sig"):
        raise AssertionError("SVG export lost gradient, geometry, or animation")
    if fixture == "layered-mask":
        mask_paths = [[path for path in mask.iter() if path.tag.rsplit("}", 1)[-1] == "path"]
                      for mask in svg.iter() if mask.tag.rsplit("}", 1)[-1] == "mask"]
        if not any(len(paths) == 2 and paths[1].get("fill", "").startswith("url(#") for paths in mask_paths):
            raise AssertionError("SVG export lost the ordered solid/gradient mask paint stack")
    lottie_path = project / "Beacon-export.json"
    lottie = json.loads(lottie_path.read_text(encoding="utf-8-sig"))
    def animated(obj):
        if isinstance(obj, dict):
            return obj.get("a") == 1 or any(animated(v) for v in obj.values())
        return isinstance(obj, list) and any(animated(v) for v in obj)
    if not lottie.get("layers") or '"gf"' not in lottie_path.read_text(encoding="utf-8-sig") or not animated(lottie):
        raise AssertionError("Lottie export lost the layers, gradient fill, or animation")
    return {name: hashlib.sha256((project / name).read_bytes()).hexdigest()
            for name in ("Beacon-export.svg", "Beacon-export.json")}


def run_driver(driver, studio, work, key, fixture):
    project = work / key
    uri = path_project(studio / "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project)
    filename = {"baseline": "vector_release_beacon.svg",
                "masked": "vector_release_beacon_masked.svg",
                "layered-mask": "vector_release_beacon_layered_mask.svg", "contour-mask": "vector_release_beacon_contour_mask.svg", "nested-mask": "vector_release_beacon_nested_mask.svg", "recursive-mask": "vector_release_beacon_recursive_mask.svg"}[fixture]
    shutil.copyfile(studio / "tools" / filename, uri)
    snapshot_files = ("beacon-start.bmp", "beacon-shifted.bmp", "beacon-motionview.bmp", "beacon-motionview-reopened.bmp")
    actions = [
        command("motion_import_vector_browse", uri, {"targetFolder": "Motion"}),
        {"action": "step_frames", "count": 3, "dt": 0.016},
        command("motion_add_clip", extras={"name": "Sweep", "duration": 1.0}),
        command("seq_add_track", extras={"nodeIndex": 2, "propTarget": 1}),
        command("motion_add_key", extras={"timeSec": 0.0, "value": 0.0}, value=0.0),
        command("motion_add_key", extras={"timeSec": 0.75, "value": 24.0}, value=24.0),
        command("motion_set_stage_mode", extras={"mode": "animate"}),
        command("motion_scrub", extras={"timeSec": 0.0}),
        {"action": "query_ui_layout"},
        {"action": "query_motion_state"},
        capture(snapshot_files[0]),
        command("motion_scrub", extras={"timeSec": 0.75}),
        capture(snapshot_files[1]),
        command("motion_save"),
        command("motion_export_svg", "Beacon-export.svg"),
        command("motion_export_lottie", "Beacon-export.json"),
        {"action": "open_asset", "path": "ui/Hud.xaml"},
        command("xaml_set_preview_mode", extras={"enabled": True}),
        {"action": "step_frames", "count": 8, "dt": 0.016},
        capture(snapshot_files[2]),
        command("xaml_set_preview_mode", extras={"enabled": False}),
        command("xaml_set_preview_mode", extras={"enabled": True}),
        {"action": "step_frames", "count": 8, "dt": 0.016},
        capture(snapshot_files[3]),
    ]
    request = work / f"{key}-actions.json"
    request.write_text(json.dumps(actions), encoding="utf-8")
    state_path = work / f"{key}-state.json"
    env = dict(os.environ, AERO_TRACE="1", AERO_FORCE_FULL_HEADLESS_HUD="1")
    run = subprocess.run([str(driver), "--project", str(project), "--script", str(request),
                          "--out", str(state_path), "--studio-root", str(studio),
                          "--rhi-backend", key, "--lang", "en", "--theme", "DarkSlate",
                          "--width", str(WIDTH), "--height", str(HEIGHT)],
                         cwd=driver.parent, env=env, capture_output=True, timeout=120)
    stdout, stderr = run.stdout.decode("utf-8", "replace"), run.stderr.decode("utf-8", "replace")
    (work / f"{key}-stdout.log").write_text(stdout, encoding="utf-8")
    (work / f"{key}-stderr.log").write_text(stderr, encoding="utf-8")
    if not state_path.is_file():
        raise AssertionError(f"Driver returned no state (exit {run.returncode})")
    state = json.loads(state_path.read_text(encoding="utf-8-sig"))
    queries = state.get("queries") or {}
    actual = ((queries.get("ui_layout") or {}).get("window") or {}).get("ui_backend", "")
    if not actual and (state.get("state") or {}).get("ui_layout"):
        actual = state["state"]["ui_layout"].get("window", {}).get("ui_backend", "")
    normalized = re.sub("[^a-z0-9]", "", actual.lower())
    captures = TRACE.findall(stderr)
    shell_readbacks = [c for w, h, c in captures if (int(w), int(h)) == (WIDTH, HEIGHT)]
    preview_readbacks = [c for w, h, c in captures if (int(w), int(h)) != (WIDTH, HEIGHT)]
    preview_backends = PREVIEW_TRACE.findall(stderr)
    preview_native = PREVIEW_NATIVE.findall(stderr)
    if run.returncode or not state.get("ok"):
        failure = next((a.get("error", a.get("action")) for a in state.get("actions", []) if not a.get("ok")), "")
        raise AssertionError(f"Driver failed (exit {run.returncode}, actual backend {actual or 'unknown'}): "
                             f"{state.get('error', state.get('error_stage', failure or 'see action results'))}")
    if not any(normalized.startswith(x) for x in BACKEND[key]):
        return {"status": "unavailable", "actual_backend": actual, "reason": "Requested backend not active"}
    if key != "sw" and (len(shell_readbacks) < len(snapshot_files) or "0" in shell_readbacks[-len(snapshot_files):]):
        return {"status": "unavailable", "actual_backend": actual, "reason": "No verified native shell framebuffer readback"}
    def matches_requested(name):
        clean = re.sub("[^a-z0-9]", "", name.lower())
        return any(clean.startswith(prefix) for prefix in BACKEND[key])
    preview_native_count = sum(matches_requested(name) for name, _, _ in preview_native)
    if key != "sw" and (len(preview_backends) < 2 or not all(matches_requested(name) for name in preview_backends[-2:])
                       or preview_native_count < 2):
        return {"status": "unavailable", "actual_backend": actual,
                "reason": f"No verified {key} MotionView live preview framebuffer",
                "preview_backends": preview_backends,
                "preview_native_readbacks": preview_native}
    gl_restores = GL_RESTORE.findall(stderr)
    if key == "gl" and ("1" not in gl_restores or "0" in gl_restores):
        raise AssertionError("The standalone OpenGL preview did not verify restoring the ambient WGL context")
    assets = hashes(project, fixture)
    motion_state = queries.get("motion_state", {})
    if not motion_state.get("loaded"):
        raise AssertionError("Imported project did not expose an active Motion document")
    images = [fixture_pixels(project / file) for file in snapshot_files]
    if len(images[0].keys() ^ images[1].keys()) < 120:
        raise AssertionError("Animation scrub did not move the fixture artwork")
    soft_mask_samples = [check_soft_mask(project / file, fixture) for file in snapshot_files] if fixture != "baseline" else []
    return {"status": "pass", "actual_backend": actual, "shell_readbacks": shell_readbacks,
            "motionview_preview_backends": preview_backends,
            "motionview_preview_readbacks": preview_readbacks,
            "motionview_preview_native_readbacks": preview_native,
            "motionview_wgl_context_restores": len(gl_restores),
            "soft_mask_samples": soft_mask_samples, "exports_sha256": assets}, images


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--driver", required=True, type=Path)
    ap.add_argument("--fixture", choices=("baseline", "masked", "layered-mask", "contour-mask", "nested-mask", "recursive-mask"), default="baseline")
    ap.add_argument("--backends", default=["sw", "d3d11"], nargs="+", choices=BACKEND)
    ap.add_argument("--allow-unavailable", nargs="*", default=[], choices=BACKEND)
    ap.add_argument("--artifacts", type=Path, help="Parent for a new isolated run directory")
    args = ap.parse_args()
    args.driver = args.driver.resolve(strict=True)
    studio = Path(__file__).resolve().parent.parent
    work = Path(tempfile.mkdtemp(prefix="aerostudio-vector-release-", dir=args.artifacts))
    report, reference = {}, None
    for key in dict.fromkeys(["sw"] + args.backends):
        try:
            outcome = run_driver(args.driver, studio, work, key, args.fixture)
            if isinstance(outcome, dict):
                report[key] = outcome
                continue
            report[key], captures = outcome
            if key == "sw":
                reference = (captures, report[key]["exports_sha256"])
            elif reference:
                if report[key]["exports_sha256"] != reference[1]:
                    raise AssertionError("SVG or Lottie export depends on active backend")
                report[key]["compare_against_sw"] = [equivalent(a, b) for a, b in zip(reference[0], captures)]
        except (AssertionError, OSError, UnicodeError, ValueError, subprocess.TimeoutExpired) as exc:
            report[key] = {"status": "fail", "reason": str(exc)}
    report_path = work / "report.json"
    report_path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(report_path)
    print(json.dumps(report, indent=2))
    return 1 if any(r["status"] != "pass" and not (r["status"] == "unavailable" and k in args.allow_unavailable)
                    for k, r in report.items()) else 0


if __name__ == "__main__":
    raise SystemExit(main())
