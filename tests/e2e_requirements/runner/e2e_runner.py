from __future__ import annotations

import argparse
import datetime
import fnmatch
import json
import os
import re
import subprocess
import sys
import time
import uuid
from pathlib import Path
from typing import Any

# Ensure sibling imports work regardless of current working directory
sys.path.insert(0, str(Path(__file__).resolve().parent))

from assertions import evaluate_assertion, resolve_placeholders
from schema import VALID_SUITES, VALID_TIERS, validate_manifest
from workspace import IsolatedWorkspace


def _utc_now_iso() -> str:
    return datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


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


def _build_cpp_driver(studio_root: Path, e2e_root: Path, build_dir: Path, cmake_bin_dir: Path) -> tuple[bool, str]:
    cmake_exe = cmake_bin_dir / "cmake.exe"
    if not cmake_exe.is_file():
        return False, f"cmake.exe not found at: {cmake_exe}"

    # Determine AEROSTUDIO_BUILD_DIR (parent of Release dir if --BuildDir ends with Release/Debug)
    aero_build_root = build_dir.parent if build_dir.name.lower() in {"release", "debug", "relwithdebinfo"} else build_dir
    cpp_src = e2e_root / "cpp_driver"
    e2e_build_root = studio_root / "build_e2e"

    cfg_cmd = [
        str(cmake_exe),
        "-S",
        str(cpp_src),
        "-B",
        str(e2e_build_root),
        f"-DAEROSTUDIO_ROOT_DIR={studio_root.as_posix()}",
        f"-DAEROSTUDIO_BUILD_DIR={aero_build_root.as_posix()}",
    ]
    rc, out, err, timed_out = _run_subprocess(cfg_cmd, studio_root, timeout_sec=120)
    if timed_out or rc != 0:
        return False, f"CMake configure failed (rc={rc}, timed_out={timed_out}):\n{out}\n{err}"

    bld_cmd = [
        str(cmake_exe),
        "--build",
        str(e2e_build_root),
        "--config",
        "Release",
        "--parallel",
        "8",
    ]
    rc, out, err, timed_out = _run_subprocess(bld_cmd, studio_root, timeout_sec=240)
    if timed_out or rc != 0:
        return False, f"CMake build failed (rc={rc}, timed_out={timed_out}):\n{out}\n{err}"

    return True, f"Built cpp_driver Release targets into {e2e_build_root}"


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


def _parse_suite_filter(raw: str) -> set[str]:
    if not raw or raw.strip().lower() == "all":
        return set(VALID_SUITES)
    suites: set[str] = set()
    for part in re.split(r"[\s,]+", raw.strip()):
        p = part.strip()
        if not p:
            continue
        if p not in VALID_SUITES:
            raise ValueError(f"Invalid suite '{p}' (expected one of {sorted(VALID_SUITES)} or all)")
        suites.add(p)
    if not suites:
        raise ValueError("Empty suite filter")
    return suites


def _matches_filter(manifest: dict[str, Any], rel_path: str, pattern: str) -> bool:
    if not pattern:
        return True
    p_low = pattern.lower()
    haystacks = [
        str(manifest.get("id", "")),
        str(manifest.get("title", "")),
        str(manifest.get("feature_area", "")),
        rel_path,
    ]
    for h in haystacks:
        if p_low in h.lower() or fnmatch.fnmatch(h.lower(), p_low):
            return True
    return False


def _discover_manifests(e2e_root: Path) -> list[Path]:
    found: list[Path] = []
    for tier_num in sorted(VALID_TIERS):
        tdir = e2e_root / f"tier{tier_num}"
        if not tdir.is_dir():
            continue
        found.extend(sorted(tdir.rglob("*.e2e.json")))
    return found


_SHORTHAND_ASSERTION_MAP = [
    ("assert_stdout_contains", "stdout_contains"),
    ("assert_stdout_not_contains", "stdout_not_contains"),
    ("assert_stdout_regex", "stdout_regex"),
    ("assert_stderr_contains", "stderr_contains"),
    ("assert_stderr_not_contains", "stderr_not_contains"),
]


def _expand_exec_shorthand_assertions(step: dict[str, Any]) -> tuple[list[dict[str, Any]], list[str]]:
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
) -> dict[str, Any]:
    test_id = str(manifest["id"])
    t_start = time.monotonic()
    ws = IsolatedWorkspace(
        run_id=run_id,
        test_id=test_id,
        studio_root=studio_root,
        e2e_root=e2e_root,
        manifest_dir=manifest_path.parent,
        ws_config=manifest.get("workspace"),
    )

    test_result: dict[str, Any] = {
        "id": test_id,
        "title": manifest["title"],
        "tier": manifest["tier"],
        "suite": manifest["suite"],
        "feature_area": manifest["feature_area"],
        "manifest": manifest_path.relative_to(e2e_root).as_posix(),
        "status": "failed",
        "duration_sec": 0.0,
        "steps": [],
        "errors": [],
        "workspace_kept": None,
    }

    try:
        ws.setup()

        # Pre-snapshot any repo paths referenced by file_not_modified_in_repo
        top_assertions = manifest.get("assertions") or []
        repo_paths_to_watch: list[str] = []
        for a in top_assertions:
            if a.get("type") == "file_not_modified_in_repo":
                repo_paths_to_watch.extend(a.get("paths") or [])
        for s in manifest.get("steps") or []:
            for a in s.get("assertions") or []:
                if a.get("type") == "file_not_modified_in_repo":
                    repo_paths_to_watch.extend(a.get("paths") or [])
        if repo_paths_to_watch:
            ws.snapshot_repo_paths(repo_paths_to_watch)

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

        last_stdout = ""
        last_stderr = ""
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
                    msg = f"Target executable missing (build may be absent or mid-rebuild): {exe_path}"
                    step_rec["status"] = "failed"
                    step_rec["errors"].append(msg)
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
                    last_stdout, last_stderr = out, err
                    step_rec["exit_code"] = rc
                    step_rec["stdout_tail"] = out[-1500:]
                    step_rec["stderr_tail"] = err[-1500:]

                    if timed_out:
                        msg = f"Step timed out after {step_timeout}s"
                        step_rec["errors"].append(msg)

                    expected_codes = step.get("expected_exit_codes")
                    if expected_codes is None:
                        expected_codes = [int(step.get("expected_exit_code", 0))]
                    if rc not in expected_codes:
                        step_rec["errors"].append(f"Expected exit code in {expected_codes}, got {rc}")

                    step_assertions, expand_errs = _expand_exec_shorthand_assertions(step)
                    step_rec["errors"].extend(expand_errs)
                    for a in step_assertions:
                        step_rec["errors"].extend(
                            evaluate_assertion(a, ws, vars_map, last_stdout, last_stderr, last_state)
                        )

            elif stype == "headless_session":
                driver_exe = e2e_build_dir / "aero_e2e_driver.exe"
                if not driver_exe.is_file():
                    msg = f"Headless driver missing (run with --BuildDriver first): {driver_exe}"
                    step_rec["status"] = "failed"
                    step_rec["errors"].append(msg)
                else:
                    actions_file = ws.scratch_dir / f"step_{sidx}_actions.json"
                    state_file = ws.scratch_dir / f"step_{sidx}_state.json"
                    resolved_actions = resolve_placeholders(step["actions"], vars_map)
                    actions_file.write_text(json.dumps(resolved_actions, indent=2), encoding="utf-8")

                    cmd = [
                        str(driver_exe),
                        "--studio-root",
                        str(studio_root),
                        "--project",
                        str(ws.ws_dir),
                        "--actions",
                        str(actions_file),
                        "--out-state",
                        str(state_file),
                    ]
                    if step.get("lang"):
                        cmd.extend(["--lang", str(resolve_placeholders(step["lang"], vars_map))])
                    if step.get("rhi_backend"):
                        cmd.extend(["--rhi-backend", str(step["rhi_backend"])])
                    if step.get("width"):
                        cmd.extend(["--width", str(step["width"])])
                    if step.get("height"):
                        cmd.extend(["--height", str(step["height"])])
                    if step.get("dpi_scale"):
                        cmd.extend(["--dpi-scale", str(step["dpi_scale"])])

                    rc, out, err, timed_out = _run_subprocess(cmd, ws.ws_dir, step_timeout)
                    last_stdout, last_stderr = out, err
                    step_rec["exit_code"] = rc
                    step_rec["stdout_tail"] = out[-1500:]
                    step_rec["stderr_tail"] = err[-1500:]

                    if timed_out:
                        step_rec["errors"].append(f"headless_session timed out after {step_timeout}s")

                    expected_codes = step.get("expected_exit_codes")
                    if expected_codes is None:
                        expected_codes = [int(step.get("expected_exit_code", 0))]
                    if rc not in expected_codes:
                        step_rec["errors"].append(f"Expected driver exit code in {expected_codes}, got {rc}")

                    if state_file.is_file():
                        try:
                            last_state = json.loads(state_file.read_text(encoding="utf-8"))
                        except Exception as exc:
                            step_rec["errors"].append(f"Failed to parse driver out-state JSON: {exc}")
                    else:
                        step_rec["errors"].append(f"Driver did not emit out-state file: {state_file}")

                    step_assertions, expand_errs = _expand_exec_shorthand_assertions(step)
                    step_rec["errors"].extend(expand_errs)
                    for a in step_assertions:
                        step_rec["errors"].extend(
                            evaluate_assertion(a, ws, vars_map, last_stdout, last_stderr, last_state)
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
                last_stdout, last_stderr = out, err
                step_rec["exit_code"] = rc
                step_rec["stdout_tail"] = out[-1500:]
                step_rec["stderr_tail"] = err[-1500:]
                if timed_out:
                    step_rec["errors"].append(f"python_check timed out after {step_timeout}s")
                expected_code = int(step.get("expected_exit_code", 0))
                if rc != expected_code:
                    step_rec["errors"].append(f"Expected python_check exit {expected_code}, got {rc}")
                step_assertions, expand_errs = _expand_exec_shorthand_assertions(step)
                step_rec["errors"].extend(expand_errs)
                for a in step_assertions:
                    step_rec["errors"].extend(
                        evaluate_assertion(a, ws, vars_map, last_stdout, last_stderr, last_state)
                    )

            elif stype == "file_assert":
                for a in step.get("assertions") or []:
                    step_rec["errors"].extend(
                        evaluate_assertion(a, ws, vars_map, last_stdout, last_stderr, last_state)
                    )

            step_rec["duration_sec"] = round(time.monotonic() - st0, 4)
            if step_rec["errors"]:
                step_rec["status"] = "failed"
                for e in step_rec["errors"]:
                    all_errors.append(f"[{step_name}] {e}")
            test_result["steps"].append(step_rec)

            if step_rec["status"] == "failed" and step.get("stop_on_fail", True):
                break

        # Top-level assertions
        for a in top_assertions:
            errs = evaluate_assertion(a, ws, vars_map, last_stdout, last_stderr, last_state)
            all_errors.extend(errs)

        test_result["errors"] = all_errors
        test_result["status"] = "passed" if not all_errors else "failed"

    except Exception as exc:
        test_result["errors"].append(f"Harness exception: {exc}")
        test_result["status"] = "failed"
    finally:
        test_result["duration_sec"] = round(time.monotonic() - t_start, 4)
        if test_result["status"] != "passed" and keep_on_failure:
            test_result["workspace_kept"] = str(ws.ws_dir)
        else:
            ws.cleanup()

    return test_result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="AeroStudio E2E Requirements Runner")
    parser.add_argument("--tier", default="all")
    parser.add_argument("--suite", default="all")
    parser.add_argument("--build-dir", required=True)
    parser.add_argument("--studio-root", required=True)
    parser.add_argument("--e2e-build-dir", required=True)
    parser.add_argument("--cmake-bin-dir", required=True)
    parser.add_argument("--build-driver", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--validate-suite", action="store_true")
    parser.add_argument("--filter", default="")
    parser.add_argument("--keep-workspaces-on-failure", action="store_true")
    parser.add_argument("--out-report", default="")

    args = parser.parse_args(argv)

    studio_root = Path(args.studio_root).resolve()
    e2e_root = Path(__file__).resolve().parent.parent
    build_dir = Path(args.build_dir).resolve()
    e2e_build_dir = Path(args.e2e_build_dir).resolve()
    cmake_bin_dir = Path(args.cmake_bin_dir).resolve()

    try:
        tier_filter = _parse_tier_filter(args.tier)
        suite_filter = _parse_suite_filter(args.suite)
    except ValueError as exc:
        print(f"[E2E ERROR] {exc}", file=sys.stderr)
        return 2

    if args.build_driver and not args.dry_run:
        print("[E2E] Configuring & building cpp_driver into build_e2e/ (Release)...")
        ok, msg = _build_cpp_driver(studio_root, e2e_root, build_dir, cmake_bin_dir)
        if not ok:
            print(f"[E2E ERROR] {msg}", file=sys.stderr)
            return 2
        print(f"[E2E] {msg}")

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

    selected: list[tuple[Path, dict[str, Any]]] = []
    for mpath, manifest in valid_entries:
        rel_path = mpath.relative_to(e2e_root).as_posix()
        if manifest["tier"] not in tier_filter:
            continue
        if manifest["suite"] not in suite_filter:
            continue
        if not _matches_filter(manifest, rel_path, args.filter):
            continue
        selected.append((mpath, manifest))

    mode = "validate_only" if (args.validate_suite and not args.dry_run) else (
        "dry_run" if args.dry_run else "live"
    )
    if args.validate_suite and args.dry_run:
        mode = "validate_and_dry_run"

    run_id = uuid.uuid4().hex[:10]
    t_suite_start = time.monotonic()
    test_results: list[dict[str, Any]] = []

    if args.validate_suite or args.dry_run:
        print(
            f"[E2E] Validated {len(valid_entries)} manifest(s) across all tiers; "
            f"{len(selected)} matched filter (mode={mode})."
        )
        for mpath, manifest in selected:
            rel_path = mpath.relative_to(e2e_root).as_posix()
            if args.dry_run:
                print(
                    f"  [DRY-RUN] {manifest['id']} (tier={manifest['tier']}, suite={manifest['suite']}) "
                    f"- {manifest['title']} [{rel_path}]"
                )
            test_results.append(
                {
                    "id": manifest["id"],
                    "title": manifest["title"],
                    "tier": manifest["tier"],
                    "suite": manifest["suite"],
                    "feature_area": manifest["feature_area"],
                    "manifest": rel_path,
                    "status": "validated" if args.validate_suite else "dry_run",
                    "duration_sec": 0.0,
                    "steps": [
                        {"name": s["name"], "type": s["type"], "status": "planned"}
                        for s in manifest["steps"]
                    ],
                    "errors": [],
                    "workspace_kept": None,
                }
            )
    else:
        print(f"[E2E] Running {len(selected)} test(s) (run_id={run_id})...")
        for mpath, manifest in selected:
            res = _run_single_test(
                manifest=manifest,
                manifest_path=mpath,
                run_id=run_id,
                studio_root=studio_root,
                e2e_root=e2e_root,
                build_dir=build_dir,
                e2e_build_dir=e2e_build_dir,
                cmake_bin_dir=cmake_bin_dir,
                keep_on_failure=args.keep_workspaces_on_failure,
            )
            test_results.append(res)
            tag = "PASS" if res["status"] == "passed" else "FAIL"
            print(f"  [{tag}] {res['id']} ({res['duration_sec']:.2f}s) - {res['title']}")
            if res["status"] != "passed":
                for err in res["errors"]:
                    print(f"      -> {err}")
                if res["workspace_kept"]:
                    print(f"      -> workspace kept at: {res['workspace_kept']}")

    total_dur = round(time.monotonic() - t_suite_start, 4)
    passed_count = sum(1 for r in test_results if r["status"] in {"passed", "validated", "dry_run"})
    failed_count = sum(1 for r in test_results if r["status"] == "failed")

    report = {
        "schema_version": 1,
        "run_id": run_id,
        "timestamp_utc": _utc_now_iso(),
        "mode": mode,
        "filters": {
            "tiers": sorted(tier_filter),
            "suites": sorted(suite_filter),
            "filter": args.filter,
        },
        "paths": {
            "studio_root": str(studio_root),
            "build_dir": str(build_dir),
            "e2e_build_dir": str(e2e_build_dir),
        },
        "summary": {
            "total_discovered": len(valid_entries),
            "total_selected": len(test_results),
            "passed": passed_count,
            "failed": failed_count,
            "duration_sec": total_dur,
        },
        "tests": test_results,
    }

    if args.out_report:
        out_p = Path(args.out_report)
        if not out_p.is_absolute():
            out_p = studio_root / out_p
        out_p.parent.mkdir(parents=True, exist_ok=True)
        out_p.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(f"[E2E] Report written to: {out_p}")

    print(
        f"[E2E] Summary: selected={len(test_results)}, passed={passed_count}, "
        f"failed={failed_count}, duration={total_dur:.2f}s"
    )
    return 0 if failed_count == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
