from __future__ import annotations

import argparse
import datetime
import filecmp
import fnmatch
import json
import os
import re
import struct
import subprocess
import sys
import time
import uuid
import zlib
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))

from assertions import evaluate_assertion, resolve_placeholders
from schema import VALID_MILESTONES, VALID_TIERS, validate_manifest
from workspace import DEFAULT_WATCHED_REPO_PATHS, IsolatedWorkspace


def _utc_now_iso() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def _convert_bmp_to_png(bmp_path: Path, png_path: Path) -> bool:
    raw = bmp_path.read_bytes()
    if len(raw) < 54 or raw[:2] != b"BM":
        return False
    data_off = struct.unpack_from("<I", raw, 10)[0]
    width, height_signed = struct.unpack_from("<ii", raw, 18)
    bpp = struct.unpack_from("<H", raw, 28)[0]
    if width <= 0 or height_signed == 0 or bpp not in (24, 32):
        return False
    top_down = height_signed < 0
    height = abs(height_signed)
    bytes_per_px = bpp // 8
    src_stride = ((width * bytes_per_px + 3) // 4) * 4
    if data_off + src_stride * height > len(raw):
        return False

    scanlines = bytearray()
    for y in range(height):
        src_y = y if top_down else (height - 1 - y)
        row_off = data_off + src_y * src_stride
        scanlines.append(0)  # PNG filter type 0 (None)
        if bpp == 32:
            mv = memoryview(raw)[row_off : row_off + width * 4]
            row_rgb = bytearray(width * 3)
            row_rgb[0::3] = mv[2::4]
            row_rgb[1::3] = mv[1::4]
            row_rgb[2::3] = mv[0::4]
            scanlines.extend(row_rgb)
        else:
            mv = memoryview(raw)[row_off : row_off + width * 3]
            row_rgb = bytearray(width * 3)
            row_rgb[0::3] = mv[2::3]
            row_rgb[1::3] = mv[1::3]
            row_rgb[2::3] = mv[0::3]
            scanlines.extend(row_rgb)

    def _chunk(tag: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(tag)
        crc = zlib.crc32(payload, crc) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(scanlines), level=6)
    png_bytes = b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", idat) + _chunk(b"IEND", b"")
    png_path.parent.mkdir(parents=True, exist_ok=True)
    png_path.write_bytes(png_bytes)
    return True


def _kill_process_tree(proc: subprocess.Popen[bytes]) -> None:
    if os.name == "nt":
        try:
            subprocess.run(
                ["taskkill", "/T", "/F", "/PID", str(proc.pid)],
                capture_output=True,
                timeout=10,
            )
        except Exception:
            pass
    try:
        proc.kill()
    except Exception:
        pass


def _run_subprocess(
    cmd: list[str],
    cwd: Path,
    timeout_sec: float,
    env_overrides: dict[str, str] | None = None,
    stdin_text: str | None = None,
) -> tuple[int, str, str, bool]:
    env = os.environ.copy()
    if env_overrides:
        env.update(env_overrides)

    creationflags = 0
    if os.name == "nt" and hasattr(subprocess, "CREATE_NEW_PROCESS_GROUP"):
        creationflags = subprocess.CREATE_NEW_PROCESS_GROUP

    proc = subprocess.Popen(
        cmd,
        cwd=str(cwd),
        env=env,
        stdin=subprocess.PIPE if stdin_text is not None else None,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        creationflags=creationflags,
    )

    timed_out = False
    stdin_bytes = stdin_text.encode("utf-8") if stdin_text is not None else None
    try:
        out_b, err_b = proc.communicate(input=stdin_bytes, timeout=timeout_sec)
    except subprocess.TimeoutExpired:
        timed_out = True
        _kill_process_tree(proc)
        try:
            out_b, err_b = proc.communicate(timeout=5)
        except Exception:
            out_b, err_b = b"", b""

    stdout_str = (out_b or b"").decode("utf-8", errors="replace")
    stderr_str = (err_b or b"").decode("utf-8", errors="replace")
    return proc.returncode if proc.returncode is not None else -1, stdout_str, stderr_str, timed_out


def _build_cpp_driver(
    studio_root: Path,
    e2e_root: Path,
    build_dir: Path,
    e2e_build_dir: Path,
    cmake_bin_dir: Path,
) -> tuple[bool, str]:
    cmake_exe = cmake_bin_dir / "cmake.exe"
    if not cmake_exe.is_file():
        return False, f"cmake.exe not found at: {cmake_exe}"

    aero_build_root = (
        build_dir.parent if build_dir.name.lower() in {"release", "debug", "relwithdebinfo"} else build_dir
    )
    e2e_cmake_root = (
        e2e_build_dir.parent
        if e2e_build_dir.name.lower() in {"release", "debug", "relwithdebinfo"}
        else e2e_build_dir
    )
    cpp_src = e2e_root / "cpp_driver"

    cfg_cmd = [
        str(cmake_exe),
        "-S",
        str(cpp_src),
        "-B",
        str(e2e_cmake_root),
        f"-DAEROSTUDIO_ROOT_DIR={studio_root.as_posix()}",
        f"-DAEROSTUDIO_BUILD_DIR={aero_build_root.as_posix()}",
    ]
    rc, out, err, timed_out = _run_subprocess(cfg_cmd, studio_root, timeout_sec=120)
    if timed_out or rc != 0:
        return False, f"CMake configure failed (rc={rc}, timed_out={timed_out}):\n{out}\n{err}"

    bld_cmd = [
        str(cmake_exe),
        "--build",
        str(e2e_cmake_root),
        "--config",
        "Release",
        "--parallel",
        "8",
    ]
    rc, out, err, timed_out = _run_subprocess(bld_cmd, studio_root, timeout_sec=240)
    if timed_out or rc != 0:
        return False, f"CMake build failed (rc={rc}, timed_out={timed_out}):\n{out}\n{err}"

    return True, f"Built unified_e2e_driver (Release) into {e2e_cmake_root}"


def _driver_needs_rebuild(build_dir: Path, e2e_build_dir: Path, e2e_root: Path) -> bool:
    if build_dir.name.lower() in {"release", "debug", "relwithdebinfo"}:
        aero_build_root = build_dir.parent
        aero_lib_dir = build_dir
    elif (build_dir / "Release").is_dir():
        aero_build_root = build_dir
        aero_lib_dir = build_dir / "Release"
    else:
        aero_build_root = build_dir
        aero_lib_dir = build_dir

    if e2e_build_dir.name.lower() in {"release", "debug", "relwithdebinfo"}:
        e2e_out_dir = e2e_build_dir
    elif (e2e_build_dir / "Release").is_dir() or not (e2e_build_dir / "unified_e2e_driver.exe").is_file():
        e2e_out_dir = e2e_build_dir / "Release"
    else:
        e2e_out_dir = e2e_build_dir

    driver_exe = e2e_out_dir / "unified_e2e_driver.exe"
    if not driver_exe.is_file():
        return True
    drv_mtime = driver_exe.stat().st_mtime
    deps = [
        aero_lib_dir / "aero_studio_core.lib",
        aero_lib_dir / "aero_studio_authoring.lib",
        aero_lib_dir / "aero_studio_bridge.lib",
        aero_lib_dir / "aero_studio_foundation.lib",
        e2e_root / "cpp_driver" / "unified_e2e_driver.cpp",
    ]
    for dep in deps:
        if dep.is_file() and dep.stat().st_mtime > drv_mtime:
            return True

    stage_stamp = e2e_out_dir / "unified_e2e_driver.stage"
    build_definition = e2e_root / "cpp_driver" / "CMakeLists.txt"
    stage_mtime = stage_stamp.stat().st_mtime if stage_stamp.is_file() else drv_mtime
    if build_definition.is_file() and build_definition.stat().st_mtime > stage_mtime:
        return True

    src_aeropkg_candidates = [
        aero_build_root / "packages" / "Aero.UI.Workbench.aeropkg",
        aero_lib_dir / "packages" / "Aero.UI.Workbench.aeropkg",
    ]
    src_aeropkg = next((p for p in src_aeropkg_candidates if p.is_file()), None)
    staged_aeropkg = e2e_out_dir / "packages" / "Aero.UI.Workbench.aeropkg"
    if src_aeropkg is not None:
        if not staged_aeropkg.is_file():
            return True
        if not filecmp.cmp(src_aeropkg, staged_aeropkg, shallow=False):
            return True

    return False


def _parse_tier_filter(raw: str) -> set[int]:
    if not raw or raw.strip().lower() == "all":
        return set(VALID_TIERS)
    tiers: set[int] = set()
    for part in re.split(r"[\s,]+", raw.strip()):
        p = part.strip()
        if not p:
            continue
        val = int(p)
        if val not in VALID_TIERS:
            raise ValueError(f"Invalid tier '{p}' (expected 1..4 or all)")
        tiers.add(val)
    if not tiers:
        raise ValueError("Empty tier filter")
    return tiers


def _parse_milestone_filter(raw: str) -> set[str]:
    if not raw or raw.strip().lower() == "all":
        return set(VALID_MILESTONES)
    milestones: set[str] = set()
    for part in re.split(r"[\s,]+", raw.strip()):
        p = part.strip().upper()
        if not p:
            continue
        if p not in VALID_MILESTONES:
            raise ValueError(f"Invalid milestone '{p}' (expected one of {sorted(VALID_MILESTONES)} or all)")
        milestones.add(p)
    if not milestones:
        raise ValueError("Empty milestone filter")
    return milestones


def _matches_filter(manifest: dict[str, Any], rel_path: str, pattern: str) -> bool:
    if not pattern:
        return True
    p_low = pattern.lower()
    haystacks = [
        str(manifest.get("id", "")),
        str(manifest.get("title", "")),
        str(manifest.get("feature", "")),
        str(manifest.get("milestone", "")),
        rel_path,
    ]
    for h in haystacks:
        if p_low in h.lower() or fnmatch.fnmatch(h.lower(), p_low):
            return True
    return False


def _discover_manifests(e2e_root: Path) -> list[Path]:
    specs_root = e2e_root / "specs"
    if not specs_root.is_dir():
        return []
    return sorted(specs_root.rglob("*.e2e.json"))


_SHORTHAND_ASSERTION_MAP = [
    ("assert_stdout_contains", "stdout_contains"),
    ("assert_stdout_not_contains", "stdout_not_contains"),
    ("assert_stdout_regex", "stdout_regex"),
    ("assert_stderr_contains", "stderr_contains"),
    ("assert_stderr_not_contains", "stderr_not_contains"),
]


def _expand_step_assertions(step: dict[str, Any]) -> tuple[list[dict[str, Any]], list[str]]:
    expanded: list[dict[str, Any]] = []
    errors: list[str] = []
    for key, atype in _SHORTHAND_ASSERTION_MAP:
        if key not in step:
            continue
        vals = step[key]
        if (
            not isinstance(vals, list)
            or not vals
            or not all(isinstance(v, str) and len(v.strip()) > 0 for v in vals)
        ):
            errors.append(
                f"Malformed shorthand assertion '{key}': expected non-empty list of non-empty strings"
            )
        else:
            expanded.append({"type": atype, "values": vals})
    raw_assertions = step.get("assertions")
    if raw_assertions is not None:
        if not isinstance(raw_assertions, list):
            errors.append("Malformed 'assertions': expected a list")
        else:
            expanded.extend(raw_assertions)
    return expanded, errors


def _run_single_test(
    manifest: dict[str, Any],
    manifest_path: Path,
    run_id: str,
    studio_root: Path,
    e2e_root: Path,
    build_dir: Path,
    e2e_build_dir: Path,
    cmake_bin_dir: Path,
    keep_on_failure: bool,
    screenshot_out_dir: Path | None = None,
) -> dict[str, Any]:
    test_id = str(manifest["id"])
    t_start = time.monotonic()
    ws_cfg = manifest.get("workspace")
    ws = IsolatedWorkspace(
        run_id=run_id,
        test_id=test_id,
        studio_root=studio_root,
        e2e_root=e2e_root,
        manifest_dir=manifest_path.parent,
        ws_config=ws_cfg,
    )

    test_result: dict[str, Any] = {
        "id": test_id,
        "title": manifest["title"],
        "tier": manifest["tier"],
        "milestone": manifest["milestone"],
        "feature": manifest["feature"],
        "manifest": manifest_path.relative_to(e2e_root).as_posix(),
        "status": "failed",
        "duration_sec": 0.0,
        "steps": [],
        "errors": [],
        "workspace_kept": None,
    }

    try:
        ws.setup()

        top_assertions = manifest.get("assertions") or []
        repo_paths_to_watch: list[str] = list(DEFAULT_WATCHED_REPO_PATHS)
        if isinstance(ws_cfg, dict) and isinstance(ws_cfg.get("watch_repo_paths"), list):
            repo_paths_to_watch.extend(str(p) for p in ws_cfg["watch_repo_paths"])
        for a in top_assertions:
            if a.get("type") == "file_not_modified_in_repo":
                repo_paths_to_watch.extend(a.get("paths") or [])
        for s in manifest.get("steps") or []:
            for a in s.get("assertions") or []:
                if a.get("type") == "file_not_modified_in_repo":
                    repo_paths_to_watch.extend(a.get("paths") or [])

        vars_map = {
            "WORKSPACE": str(ws.ws_dir),
            "STUDIO_ROOT": str(studio_root),
            "BUILD_DIR": str(build_dir),
            "E2E_BUILD_DIR": str(e2e_build_dir),
            "CMAKE_BIN_DIR": str(cmake_bin_dir),
            "FIXTURES_DIR": str(e2e_root / "fixtures"),
            "TEST_DIR": str(manifest_path.parent),
            "TEMP_DIR": str(ws.scratch_dir),
        }

        dedup_watch = list(dict.fromkeys(resolve_placeholders(repo_paths_to_watch, vars_map)))
        ws.snapshot_repo_paths(dedup_watch)

        last_stdout = ""
        last_stderr = ""
        last_exit_code: int | None = None
        last_state: dict[str, Any] | None = None
        all_errors: list[str] = []

        for sidx, step in enumerate(manifest["steps"]):
            step_name = str(step["name"])
            stype = str(step["type"])
            step_timeout = float(step.get("timeout_sec", manifest.get("timeout_sec", 30)))
            step_rec: dict[str, Any] = {
                "name": step_name,
                "type": stype,
                "status": "passed",
                "exit_code": None,
                "duration_sec": 0.0,
                "errors": [],
            }
            st0 = time.monotonic()

            if stype == "exec":
                exe_str = resolve_placeholders(step["executable"], vars_map)
                exe_path = Path(exe_str)
                if not exe_path.is_file():
                    step_rec["status"] = "blocked"
                    step_rec["errors"].append(f"Target executable missing: {exe_path}")
                else:
                    args = [str(resolve_placeholders(a, vars_map)) for a in (step.get("args") or [])]
                    cwd = Path(resolve_placeholders(step.get("cwd", "${WORKSPACE}"), vars_map))
                    env_ovr = {
                        str(k): str(resolve_placeholders(v, vars_map))
                        for k, v in (step.get("env") or {}).items()
                    }
                    stdin_txt = (
                        str(resolve_placeholders(step["stdin"], vars_map))
                        if step.get("stdin") is not None
                        else None
                    )
                    rc, out, err, timed_out = _run_subprocess(
                        [str(exe_path), *args], cwd, step_timeout, env_ovr, stdin_txt
                    )
                    last_stdout, last_stderr, last_exit_code = out, err, rc
                    step_rec["exit_code"] = rc
                    step_rec["stdout_tail"] = out[-1500:]
                    step_rec["stderr_tail"] = err[-1500:]

                    if timed_out:
                        step_rec["errors"].append(f"Step timed out after {step_timeout}s")

                    expected_codes = step.get("expected_exit_codes")
                    if expected_codes is None:
                        expected_codes = [int(step.get("expected_exit_code", 0))]
                    if rc not in expected_codes:
                        step_rec["errors"].append(f"Expected exit code in {expected_codes}, got {rc}")

                    step_assertions, expand_errs = _expand_step_assertions(step)
                    step_rec["errors"].extend(expand_errs)
                    for a in step_assertions:
                        step_rec["errors"].extend(
                            evaluate_assertion(
                                a, ws, vars_map, last_stdout, last_stderr, last_state, last_exit_code
                            )
                        )

            elif stype == "driver_session":
                driver_exe = e2e_build_dir / "unified_e2e_driver.exe"
                if not driver_exe.is_file():
                    step_rec["status"] = "blocked"
                    step_rec["errors"].append(f"Driver missing (run with --BuildDriver): {driver_exe}")
                else:
                    actions_file = ws.scratch_dir / f"step_{sidx}_actions.json"
                    state_file = ws.scratch_dir / f"step_{sidx}_state.json"
                    resolved_actions = resolve_placeholders(step["actions"], vars_map)
                    actions_file.write_text(json.dumps(resolved_actions, indent=2), encoding="utf-8")

                    cmd = [
                        str(driver_exe),
                        "--studio-root",
                        str(studio_root),
                        "--script",
                        str(actions_file),
                        "--out",
                        str(state_file),
                    ]
                    if not step.get("no_ui"):
                        project_arg = str(resolve_placeholders(step.get("project", "${WORKSPACE}"), vars_map))
                        if project_arg:
                            cmd.extend(["--project", project_arg])
                    else:
                        cmd.append("--no-ui")

                    if step.get("lang"):
                        cmd.extend(["--lang", str(resolve_placeholders(step["lang"], vars_map))])
                    if step.get("theme"):
                        cmd.extend(["--theme", str(resolve_placeholders(step["theme"], vars_map))])
                    if step.get("rhi_backend"):
                        cmd.extend(["--rhi-backend", str(step["rhi_backend"])])
                    if step.get("width"):
                        cmd.extend(["--width", str(step["width"])])
                    if step.get("height"):
                        cmd.extend(["--height", str(step["height"])])
                    if step.get("dpi_scale"):
                        cmd.extend(["--dpi-scale", str(step["dpi_scale"])])
                    if step.get("enable_runtime_host"):
                        cmd.append("--enable-runtime-host")
                    if step.get("runtime_host_exe"):
                        cmd.extend(["--runtime-host-exe", str(resolve_placeholders(step["runtime_host_exe"], vars_map))])

                    rc, out, err, timed_out = _run_subprocess(cmd, ws.ws_dir, step_timeout)
                    last_stdout, last_stderr, last_exit_code = out, err, rc
                    step_rec["exit_code"] = rc
                    step_rec["stdout_tail"] = out[-1500:]
                    step_rec["stderr_tail"] = err[-1500:]

                    if timed_out:
                        step_rec["errors"].append(f"driver_session timed out after {step_timeout}s")

                    expected_codes = step.get("expected_exit_codes")
                    if expected_codes is None:
                        expected_codes = [int(step.get("expected_exit_code", 0))]
                    if rc not in expected_codes:
                        step_rec["errors"].append(f"Expected driver exit code in {expected_codes}, got {rc}")

                    if state_file.is_file():
                        try:
                            last_state = json.loads(state_file.read_text(encoding="utf-8"))
                        except Exception as exc:
                            step_rec["errors"].append(f"Failed to parse driver result JSON: {exc}")
                    else:
                        step_rec["errors"].append(f"Driver did not emit result JSON: {state_file}")

                    step_assertions, expand_errs = _expand_step_assertions(step)
                    step_rec["errors"].extend(expand_errs)
                    for a in step_assertions:
                        step_rec["errors"].extend(
                            evaluate_assertion(
                                a, ws, vars_map, last_stdout, last_stderr, last_state, last_exit_code
                            )
                        )

            elif stype == "python_check":
                env_ovr = {
                    "AERO_WORKSPACE": str(ws.ws_dir),
                    "AERO_STUDIO_ROOT": str(studio_root),
                    "AERO_BUILD_DIR": str(build_dir),
                    "AERO_E2E_BUILD_DIR": str(e2e_build_dir),
                    "AERO_FIXTURES_DIR": str(e2e_root / "fixtures"),
                }
                if step.get("script"):
                    script_str = resolve_placeholders(step["script"], vars_map)
                    script_path = Path(script_str)
                    if not script_path.is_absolute():
                        if (manifest_path.parent / script_path).is_file():
                            script_path = manifest_path.parent / script_path
                        elif (e2e_root / script_path).is_file():
                            script_path = e2e_root / script_path
                        else:
                            script_path = studio_root / script_path
                    extra_args = [str(resolve_placeholders(a, vars_map)) for a in (step.get("args") or [])]
                    cmd = [sys.executable, "-u", str(script_path), *extra_args]
                else:
                    code_file = ws.scratch_dir / f"step_{sidx}_check.py"
                    code_text = str(resolve_placeholders(step["code"], vars_map))
                    code_file.write_text(code_text, encoding="utf-8")
                    cmd = [sys.executable, "-u", str(code_file)]

                rc, out, err, timed_out = _run_subprocess(cmd, ws.ws_dir, step_timeout, env_ovr)
                last_stdout, last_stderr, last_exit_code = out, err, rc
                step_rec["exit_code"] = rc
                step_rec["stdout_tail"] = out[-1500:]
                step_rec["stderr_tail"] = err[-1500:]
                if timed_out:
                    step_rec["errors"].append(f"python_check timed out after {step_timeout}s")
                expected_code = int(step.get("expected_exit_code", 0))
                if rc != expected_code:
                    step_rec["errors"].append(f"Expected python_check exit {expected_code}, got {rc}")
                step_assertions, expand_errs = _expand_step_assertions(step)
                step_rec["errors"].extend(expand_errs)
                for a in step_assertions:
                    step_rec["errors"].extend(
                        evaluate_assertion(
                            a, ws, vars_map, last_stdout, last_stderr, last_state, last_exit_code
                        )
                    )

            elif stype == "file_assert":
                for a in step.get("assertions") or []:
                    step_rec["errors"].extend(
                        evaluate_assertion(
                            a, ws, vars_map, last_stdout, last_stderr, last_state, last_exit_code
                        )
                    )

            step_rec["duration_sec"] = round(time.monotonic() - st0, 4)
            if step_rec["errors"]:
                if step_rec["status"] != "blocked":
                    step_rec["status"] = "failed"
                for e in step_rec["errors"]:
                    all_errors.append(f"[{step_name}] {e}")
            test_result["steps"].append(step_rec)

            if step_rec["status"] != "passed" and step.get("stop_on_fail", True):
                break

        blocked = any(step["status"] == "blocked" for step in test_result["steps"])
        if not blocked:
            for a in top_assertions:
                # Already collected in dedup_watch; verify once below, even on blocked runs.
                if a["type"] == "file_not_modified_in_repo":
                    continue
                all_errors.extend(
                    evaluate_assertion(a, ws, vars_map, last_stdout, last_stderr, last_state, last_exit_code)
                )

        # Immutable project/source protection still applies even when a step is blocked.
        repo_errors = ws.verify_repo_paths_unmodified(dedup_watch)
        all_errors.extend(repo_errors)

        test_result["errors"] = all_errors
        if not all_errors:
            test_result["status"] = "passed"
        elif blocked and not repo_errors and not any(step["status"] == "failed" for step in test_result["steps"]):
            test_result["status"] = "blocked"
        else:
            test_result["status"] = "failed"

    except Exception as exc:
        test_result["errors"].append(f"Harness exception: {exc}")
        test_result["status"] = "failed"
    finally:
        if screenshot_out_dir is not None and ws.ws_dir.is_dir():
            exported_pngs: list[str] = []
            for bmp_file in sorted(ws.ws_dir.glob("*.bmp")):
                png_dest = screenshot_out_dir / f"{bmp_file.stem}.png"
                try:
                    if _convert_bmp_to_png(bmp_file, png_dest):
                        exported_pngs.append(png_dest.as_posix())
                except Exception:
                    pass
            if exported_pngs:
                test_result["exported_screenshots"] = exported_pngs
        test_result["duration_sec"] = round(time.monotonic() - t_start, 4)
        if test_result["status"] != "passed" and keep_on_failure:
            test_result["workspace_kept"] = str(ws.ws_dir)
        else:
            ws.cleanup()

    return test_result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="AeroStudio Unified Workbench E2E Runner")
    parser.add_argument("--milestone", default="all")
    parser.add_argument("--tier", default="all")
    parser.add_argument("--filter", default="")
    parser.add_argument("--ids", default="", help="Comma-separated exact manifest IDs")
    parser.add_argument("--studio-root", required=True)
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--e2e-build-dir", required=True)
    parser.add_argument("--cmake-bin-dir", required=True)
    parser.add_argument("--build-driver", action="store_true")
    parser.add_argument("--validate-suite", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--keep-workspaces-on-failure", action="store_true")
    parser.add_argument("--screenshot-out-dir", default="")
    parser.add_argument("--out-report", default="")

    args = parser.parse_args(argv)

    studio_root = Path(args.studio_root).resolve()
    e2e_root = Path(__file__).resolve().parent.parent
    build_dir = Path(args.build_dir).resolve()
    e2e_build_dir = Path(args.e2e_build_dir).resolve()
    cmake_bin_dir = Path(args.cmake_bin_dir).resolve()

    try:
        tier_filter = _parse_tier_filter(args.tier)
        milestone_filter = _parse_milestone_filter(args.milestone)
    except ValueError as exc:
        print(f"[E2E ERROR] {exc}", file=sys.stderr)
        return 2

    all_manifests = _discover_manifests(e2e_root)
    seen_ids: dict[str, Path] = {}
    valid_entries: list[tuple[Path, dict[str, Any]]] = []
    validation_errors: list[str] = []

    for mpath in all_manifests:
        parsed, errs = validate_manifest(mpath, studio_root, e2e_root, seen_ids)
        if errs:
            validation_errors.extend(errs)
        elif parsed is not None:
            valid_entries.append((mpath, parsed))

    if validation_errors:
        print(f"[E2E SCHEMA ERROR] {len(validation_errors)} validation error(s):", file=sys.stderr)
        for err in validation_errors:
            print(f"  - {err}", file=sys.stderr)
        return 2

    exact_ids = {item.strip() for item in args.ids.split(",") if item.strip()}
    if args.ids and not exact_ids:
        print("[E2E ERROR] --Ids requires at least one exact manifest ID.", file=sys.stderr)
        return 2
    not_found = exact_ids - set(seen_ids)
    if not_found:
        print(f"[E2E ERROR] Unknown manifest IDs: {', '.join(sorted(not_found))}", file=sys.stderr)
        return 2

    selected: list[tuple[Path, dict[str, Any]]] = []
    for mpath, manifest in valid_entries:
        rel_path = mpath.relative_to(e2e_root).as_posix()
        if manifest["tier"] not in tier_filter:
            continue
        if manifest["milestone"] not in milestone_filter:
            continue
        if not _matches_filter(manifest, rel_path, args.filter):
            continue
        if exact_ids and manifest["id"] not in exact_ids:
            continue
        selected.append((mpath, manifest))

    if not selected:
        print("[E2E ERROR] No matching manifests; nothing was tested.", file=sys.stderr)
        return 2
    if exact_ids - {manifest["id"] for _, manifest in selected}:
        print("[E2E ERROR] A requested ID is excluded by other filters.", file=sys.stderr)
        return 2

    if args.validate_suite and args.dry_run:
        mode = "validate_and_dry_run"
    elif args.validate_suite:
        mode = "validate_only"
    elif args.dry_run:
        mode = "dry_run"
    else:
        mode = "live"

    run_id = uuid.uuid4().hex[:10]
    t_suite_start = time.monotonic()
    test_results: list[dict[str, Any]] = []

    report_path = Path(args.out_report) if args.out_report else None
    if report_path is not None:
        if not report_path.is_absolute():
            report_path = studio_root / report_path
        report_path.parent.mkdir(parents=True, exist_ok=True)

    def base_record(mpath: Path, manifest: dict[str, Any], status: str) -> dict[str, Any]:
        return {
            "id": manifest["id"],
            "title": manifest["title"],
            "tier": manifest["tier"],
            "milestone": manifest["milestone"],
            "feature": manifest["feature"],
            "manifest": mpath.relative_to(e2e_root).as_posix(),
            "status": status,
            "duration_sec": 0.0,
            "steps": [{"name": step["name"], "type": step["type"], "status": "planned"} for step in manifest["steps"]],
            "errors": [],
            "workspace_kept": None,
        }

    def counts(items: list[dict[str, Any]]) -> dict[str, int]:
        return {status.replace("-", "_"): sum(item["status"] == status for item in items)
                for status in ("passed", "failed", "blocked", "format-only", "pending")}

    timestamp = _utc_now_iso()
    test_results = [base_record(mpath, manifest, "pending" if mode == "live" else "format-only")
                    for mpath, manifest in selected]

    def checkpoint(complete: bool) -> dict[str, Any]:
        totals = counts(test_results)
        summary = {
            "total_discovered": len(valid_entries),
            "total_selected": len(test_results),
            **totals,
            "duration_sec": round(time.monotonic() - t_suite_start, 4),
            "by_tier": {
                f"tier{tier}": {"total": len(items), **counts(items)}
                for tier in sorted(VALID_TIERS)
                for items in [[item for item in test_results if item["tier"] == tier]]
            },
        }
        if report_path is not None:
            report = {
                "schema_version": 2,
                "run_id": run_id,
                "timestamp_utc": timestamp,
                "updated_utc": _utc_now_iso(),
                "complete": complete,
                "mode": mode,
                "filters": {"tiers": sorted(tier_filter), "milestones": sorted(milestone_filter),
                            "filter": args.filter, "ids": sorted(exact_ids)},
                "paths": {"studio_root": str(studio_root), "build_dir": str(build_dir),
                          "e2e_build_dir": str(e2e_build_dir)},
                "summary": summary,
                "tests": test_results,
            }
            temp = report_path.with_name(f".{report_path.name}.{run_id}.tmp")
            temp.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            for attempt in range(20):
                try:
                    os.replace(temp, report_path)
                    break
                except PermissionError:
                    # Windows readers may hold the JSON briefly without delete sharing.
                    if attempt == 19:
                        raise
                    time.sleep(0.05)
        return summary

    need_build = args.build_driver or (mode == "live" and _driver_needs_rebuild(build_dir, e2e_build_dir, e2e_root))
    if need_build:
        print("[E2E] Configuring & building cpp_driver (Release)...")
        if mode == "live":
            checkpoint(False)
        ok, msg = _build_cpp_driver(studio_root, e2e_root, build_dir, e2e_build_dir, cmake_bin_dir)
        if not ok:
            for result in test_results:
                result["status"] = "blocked"
                result["errors"] = [f"Driver preflight failed: {msg}"]
            blocked_summary = checkpoint(True)
            print(f"[E2E ERROR] {msg}", file=sys.stderr)
            if report_path is not None:
                print(f"[E2E] Report written to: {report_path}")
            print(f"[E2E] Summary: {blocked_summary['blocked']} blocked before execution")
            return 2
        print(f"[E2E] {msg}")

    if mode != "live":
        print(f"[E2E] Validated {len(valid_entries)} manifest(s); {len(selected)} matched filter (mode={mode}).")
        if args.dry_run:
            for result in test_results:
                print(f"  [FORMAT-ONLY] {result['id']} (tier={result['tier']}, milestone={result['milestone']}, "
                      f"feature={result['feature']}) - {result['title']} [{result['manifest']}]")
    else:
        shot_dir = Path(args.screenshot_out_dir).resolve() if args.screenshot_out_dir else None
        checkpoint(False)
        print(f"[E2E] Running {len(selected)} test(s) (run_id={run_id})...")
        for index, (mpath, manifest) in enumerate(selected):
            result = _run_single_test(
                manifest=manifest,
                manifest_path=mpath,
                run_id=run_id,
                studio_root=studio_root,
                e2e_root=e2e_root,
                build_dir=build_dir,
                e2e_build_dir=e2e_build_dir,
                cmake_bin_dir=cmake_bin_dir,
                keep_on_failure=args.keep_workspaces_on_failure,
                screenshot_out_dir=shot_dir,
            )
            test_results[index] = result
            checkpoint(False)
            tag = {"passed": "PASS", "failed": "FAIL", "blocked": "BLOCKED"}[result["status"]]
            print(f"  [{tag}] ({index + 1}/{len(selected)}) {result['id']} "
                  f"({result['duration_sec']:.2f}s) - {result['title']}")
            if result["status"] != "passed":
                for err in result["errors"]:
                    print(f"      -> {err}")
                if result["workspace_kept"]:
                    print(f"      -> workspace kept at: {result['workspace_kept']}")

    summary = checkpoint(True)
    if report_path is not None:
        print(f"[E2E] Report written to: {report_path}")
    print(f"[E2E] Summary: selected={summary['total_selected']}, passed={summary['passed']}, "
          f"failed={summary['failed']}, blocked={summary['blocked']}, format_only={summary['format_only']}, "
          f"duration={summary['duration_sec']:.2f}s")
    return 0 if not (summary["failed"] or summary["blocked"]) else 1


if __name__ == "__main__":
    sys.exit(main())
