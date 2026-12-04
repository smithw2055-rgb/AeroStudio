from __future__ import annotations

import json
import re
from pathlib import Path
from typing import Any

VALID_TIERS = {1, 2, 3, 4}
VALID_MILESTONES = {"M1", "M2", "M3", "M4", "M5"}
FEATURE_RE = re.compile(r"^(F(0[1-9]|1[0-8])|PAIR|SCEN|INFRA|S2D|S3D|UXP)$")
VALID_STEP_TYPES = {"exec", "driver_session", "python_check", "file_assert"}
VALID_BMP_CHECK_KINDS = {
    "bmp_min_size",
    "bmp_non_blank",
    "bmp_region_luma",
    "bmp_region_color_presence",
}
VALID_DRIVER_ACTIONS = {
    "step_frames",
    "open_project",
    "open_asset",
    "execute_command",
    "set_language",
    "set_theme",
    "apply_layout_preset",
    "save_layout",
    "restore_layout",
    "save_all",
    "save_hotreload",
    "select_entity",
    "select_entity_by_name",
    "set_selected_entities",
    "inject_click",
    "inject_pointer_button",
    "inject_pointer_move",
    "inject_wheel",
    "inject_key",
    "inject_resize",
    "wait_ms",
    "read_member",
    "validate_project",
    "create_amob_fixture",
    "capture_bmp",
    "query_ui_layout",
    "query_document_tabs",
    "query_breadcrumbs",
    "query_capabilities",
    "query_diagnostics",
    "query_motion_state",
    "query_play_state",
    "query_scene_entities",
    "query_asset_inspector",
    "query_authoring_state",
    "query_runtime_host",
}
VALID_ASSERTION_TYPES = {
    "exit_code",
    "stdout_contains",
    "stdout_not_contains",
    "stdout_regex",
    "stderr_contains",
    "stderr_not_contains",
    "file_exists",
    "file_not_exists",
    "bytes_min_size",
    "text_contains",
    "text_not_contains",
    "json_match",
    "xml_utf8_valid",
    "state_equals",
    "state_contains",
    "layout_bounds",
    "ui_tree",
    "bmp_visual_check",
    "bmp_diff",
    "file_not_modified_in_repo",
}
SHORTHAND_ASSERTION_KEYS = (
    "assert_stdout_contains",
    "assert_stdout_not_contains",
    "assert_stdout_regex",
    "assert_stderr_contains",
    "assert_stderr_not_contains",
)


class SchemaValidationError(Exception):
    pass


def _is_non_empty_str(val: Any) -> bool:
    return isinstance(val, str) and len(val.strip()) > 0


def _is_within_root(candidate: Path, root: Path) -> bool:
    try:
        candidate.resolve().relative_to(root.resolve())
        return True
    except ValueError:
        return False


def resolve_fixture_or_repo_path(
    rel_or_abs: str,
    studio_root: Path,
    e2e_root: Path,
    manifest_dir: Path | None = None,
) -> Path | None:
    p = Path(rel_or_abs)
    candidates: list[Path] = []
    if p.is_absolute():
        candidates.append(p)
    else:
        if manifest_dir is not None:
            candidates.append(manifest_dir / p)
        candidates.append(e2e_root / p)
        candidates.append(studio_root / p)
    for c in candidates:
        if c.exists():
            return c.resolve()
    return None


def _validate_extra_files_paths(extra_files: Any, ctx: str, errors: list[str]) -> None:
    if not isinstance(extra_files, dict):
        errors.append(f"{ctx}: workspace.extra_files must be an object")
        return
    for rel_path, content in extra_files.items():
        if not _is_non_empty_str(rel_path):
            errors.append(f"{ctx}: workspace.extra_files keys must be non-empty strings")
            continue
        p = Path(rel_path)
        if p.is_absolute() or bool(p.drive) or bool(p.anchor) or ".." in p.parts or not p.parts:
            errors.append(f"{ctx}: workspace.extra_files path escapes workspace: {rel_path}")
        if not isinstance(content, (str, dict, list)):
            errors.append(f"{ctx}: workspace.extra_files['{rel_path}'] must be string, object, or array")


def _validate_workspace_source_dir(
    raw_path: Any,
    field_name: str,
    studio_root: Path,
    e2e_root: Path,
    manifest_dir: Path | None,
    ctx: str,
    errors: list[str],
) -> None:
    if not _is_non_empty_str(raw_path):
        errors.append(f"{ctx}: {field_name} must be a non-empty string or null")
        return
    p = Path(raw_path)
    if ".." in p.parts:
        errors.append(f"{ctx}: {field_name} must not contain '..' path segments: {raw_path}")
        return
    if (bool(p.drive) or bool(p.anchor)) and not p.is_absolute():
        errors.append(f"{ctx}: {field_name} must not use drive-relative or rooted path: {raw_path}")
        return
    if p.is_absolute() and not (_is_within_root(p, studio_root) or _is_within_root(p, e2e_root)):
        errors.append(f"{ctx}: {field_name} absolute path is outside studio_root/e2e_root: {raw_path}")
        return
    resolved = resolve_fixture_or_repo_path(raw_path, studio_root, e2e_root, manifest_dir)
    if resolved is None or not resolved.is_dir():
        errors.append(f"{ctx}: {field_name} directory does not exist: {raw_path}")
        return
    if not _is_within_root(resolved, studio_root):
        errors.append(f"{ctx}: {field_name} resolved path escapes studio_root: {raw_path}")


def _validate_assertions_list(assertions: Any, ctx: str, errors: list[str]) -> None:
    if not isinstance(assertions, list):
        errors.append(f"{ctx}: assertions must be a list")
        return
    for idx, item in enumerate(assertions):
        actx = f"{ctx}.assertions[{idx}]"
        if not isinstance(item, dict):
            errors.append(f"{actx} must be an object")
            continue
        atype = item.get("type")
        if not _is_non_empty_str(atype) or atype not in VALID_ASSERTION_TYPES:
            errors.append(f"{actx}: invalid assertion type '{atype}'")
            continue

        if atype == "exit_code":
            if "expected" not in item and "expected_codes" not in item:
                errors.append(f"{actx}: 'exit_code' requires 'expected' or 'expected_codes'")
        elif atype in {
            "stdout_contains",
            "stdout_not_contains",
            "stdout_regex",
            "stderr_contains",
            "stderr_not_contains",
        }:
            if "value" not in item and "values" not in item and "pattern" not in item:
                errors.append(f"{actx}: '{atype}' requires 'value', 'values', or 'pattern'")
        elif atype in {"file_exists", "file_not_exists", "bytes_min_size", "xml_utf8_valid"}:
            if not _is_non_empty_str(item.get("path")) and not isinstance(item.get("paths"), list):
                errors.append(f"{actx}: '{atype}' requires 'path' or 'paths'")
            if atype == "bytes_min_size":
                min_b = item.get("min_bytes")
                if not isinstance(min_b, int) or isinstance(min_b, bool) or min_b < 0:
                    errors.append(f"{actx}: 'bytes_min_size' requires non-negative integer 'min_bytes'")
        elif atype in {"text_contains", "text_not_contains"}:
            if not _is_non_empty_str(item.get("path")):
                errors.append(f"{actx}: '{atype}' requires 'path'")
            if "value" not in item and "values" not in item:
                errors.append(f"{actx}: '{atype}' requires 'value' or 'values'")
        elif atype == "json_match":
            if not _is_non_empty_str(item.get("path")):
                errors.append(f"{actx}: 'json_match' requires 'path'")
            if not any(k in item for k in ("equals", "contains", "exists", "min_length")):
                errors.append(f"{actx}: 'json_match' requires 'equals', 'contains', 'exists', or 'min_length'")
        elif atype in {"state_equals", "state_contains"}:
            if not _is_non_empty_str(item.get("json_path")) and not _is_non_empty_str(item.get("path")):
                errors.append(f"{actx}: '{atype}' requires 'json_path' (or 'path')")
            if not any(k in item for k in ("expected", "equals", "value", "contains")):
                errors.append(f"{actx}: '{atype}' requires 'expected' / 'equals' / 'value' / 'contains'")
        elif atype == "layout_bounds":
            if not _is_non_empty_str(item.get("target")):
                errors.append(f"{actx}: 'layout_bounds' requires 'target'")
        elif atype == "ui_tree":
            has_check = any(
                k in item
                for k in (
                    "required_visible",
                    "required_found",
                    "required_absent_in_dock",
                    "dock_contains",
                    "dock_not_contains",
                    "active_center_pane",
                )
            )
            if not has_check:
                errors.append(f"{actx}: 'ui_tree' requires at least one structural check key")
        elif atype == "bmp_visual_check":
            if not _is_non_empty_str(item.get("path")):
                errors.append(f"{actx}: 'bmp_visual_check' requires 'path'")
            checks = item.get("checks")
            if not isinstance(checks, list) or not checks:
                errors.append(f"{actx}: 'bmp_visual_check' requires non-empty 'checks' list")
            else:
                for cidx, chk in enumerate(checks):
                    if not isinstance(chk, dict):
                        errors.append(f"{actx}.checks[{cidx}]: must be an object")
                        continue
                    ckind = chk.get("kind")
                    if not _is_non_empty_str(ckind) or ckind not in VALID_BMP_CHECK_KINDS:
                        errors.append(
                            f"{actx}.checks[{cidx}]: invalid check kind '{ckind}' "
                            f"(expected one of {sorted(VALID_BMP_CHECK_KINDS)})"
                        )
        elif atype == "bmp_diff":
            if not _is_non_empty_str(item.get("path_a")) or not _is_non_empty_str(item.get("path_b")):
                errors.append(f"{actx}: 'bmp_diff' requires 'path_a' and 'path_b'")
        elif atype == "file_not_modified_in_repo":
            paths = item.get("paths")
            if not isinstance(paths, list) or not paths or not all(_is_non_empty_str(p) for p in paths):
                errors.append(f"{actx}: 'file_not_modified_in_repo' requires non-empty string list 'paths'")


def validate_manifest(
    manifest_path: Path,
    studio_root: Path,
    e2e_root: Path,
    seen_ids: dict[str, Path],
) -> tuple[dict[str, Any] | None, list[str]]:
    errors: list[str] = []
    rel_display = str(manifest_path)
    try:
        rel_display = manifest_path.relative_to(e2e_root).as_posix()
    except ValueError:
        pass

    try:
        raw_text = manifest_path.read_text(encoding="utf-8")
        data = json.loads(raw_text)
    except Exception as exc:
        return None, [f"{rel_display}: failed to parse UTF-8 JSON: {exc}"]

    if not isinstance(data, dict):
        return None, [f"{rel_display}: root JSON value must be an object"]

    if data.get("schema_version") != 1:
        errors.append(f"{rel_display}: schema_version must be 1")

    test_id = data.get("id")
    if not _is_non_empty_str(test_id):
        errors.append(f"{rel_display}: 'id' must be a non-empty string")
    else:
        if test_id in seen_ids:
            errors.append(f"{rel_display}: duplicate test id '{test_id}' (already defined in {seen_ids[test_id]})")
        else:
            seen_ids[test_id] = manifest_path

    if not _is_non_empty_str(data.get("title")):
        errors.append(f"{rel_display}: 'title' must be a non-empty string")

    tier = data.get("tier")
    if not isinstance(tier, int) or isinstance(tier, bool) or tier not in VALID_TIERS:
        errors.append(f"{rel_display}: 'tier' must be an integer in {sorted(VALID_TIERS)}")

    milestone = data.get("milestone")
    if not _is_non_empty_str(milestone) or milestone not in VALID_MILESTONES:
        errors.append(f"{rel_display}: 'milestone' must be one of {sorted(VALID_MILESTONES)}")

    feature = data.get("feature")
    if not _is_non_empty_str(feature) or not FEATURE_RE.match(feature):
        errors.append(f"{rel_display}: 'feature' must match F01..F18, PAIR, SCEN, INFRA, S2D, S3D, or UXP (got '{feature}')")

    # Directory alignment check under specs/
    specs_root = e2e_root / "specs"
    try:
        rel_parts = manifest_path.relative_to(specs_root).parts
        if len(rel_parts) < 2:
            errors.append(f"{rel_display}: manifest must reside under specs/<tier_or_infra>/...")
        else:
            top = rel_parts[0]
            if top == "infra":
                if feature != "INFRA":
                    errors.append(f"{rel_display}: specs/infra manifest must use feature='INFRA'")
            elif top in {"tier1", "tier2"}:
                expected_tier = 1 if top == "tier1" else 2
                if tier != expected_tier:
                    errors.append(f"{rel_display}: directory '{top}' does not match tier={tier}")
                if len(rel_parts) < 3 or not re.match(r"^F(0[1-9]|1[0-8])$", rel_parts[1]):
                    errors.append(f"{rel_display}: {top} manifest must reside under specs/{top}/F01..F18/")
                elif feature != rel_parts[1]:
                    errors.append(f"{rel_display}: directory '{rel_parts[1]}' does not match feature='{feature}'")
            elif top == "tier3":
                if tier != 3 or feature != "PAIR":
                    errors.append(f"{rel_display}: specs/tier3 manifest must have tier=3 and feature='PAIR'")
            elif top == "tier4":
                if tier != 4 or feature != "SCEN":
                    errors.append(f"{rel_display}: specs/tier4 manifest must have tier=4 and feature='SCEN'")
            elif top == "studio_2d_showcase":
                if tier != 4 or feature not in {"SCEN", "S2D"}:
                    errors.append(
                        f"{rel_display}: specs/studio_2d_showcase manifest must have tier=4 and feature in ('SCEN', 'S2D')"
                    )
            elif top == "studio_3d_showcase":
                if tier != 4 or feature not in {"SCEN", "S3D"}:
                    errors.append(
                        f"{rel_display}: specs/studio_3d_showcase manifest must have tier=4 and feature in ('SCEN', 'S3D')"
                    )
            elif top == "ui_ux_polish":
                if tier != 4 or feature not in {"SCEN", "UXP"}:
                    errors.append(
                        f"{rel_display}: specs/ui_ux_polish manifest must have tier=4 and feature in ('SCEN', 'UXP')"
                    )
            else:
                errors.append(f"{rel_display}: unexpected directory under specs/: '{top}'")
    except ValueError:
        errors.append(f"{rel_display}: manifest is outside specs/ ({specs_root})")

    timeout_sec = data.get("timeout_sec", 30)
    if not isinstance(timeout_sec, (int, float)) or isinstance(timeout_sec, bool) or timeout_sec <= 0:
        errors.append(f"{rel_display}: 'timeout_sec' must be a positive number")

    ws = data.get("workspace")
    if ws is not None:
        if not isinstance(ws, dict):
            errors.append(f"{rel_display}: 'workspace' must be an object or null")
        else:
            clone_from = ws.get("clone_from")
            if clone_from is not None:
                _validate_workspace_source_dir(
                    clone_from, "workspace.clone_from", studio_root, e2e_root, None, rel_display, errors
                )
            overlay_dir = ws.get("overlay_dir")
            if overlay_dir is not None:
                _validate_workspace_source_dir(
                    overlay_dir,
                    "workspace.overlay_dir",
                    studio_root,
                    e2e_root,
                    manifest_path.parent,
                    rel_display,
                    errors,
                )
            if "extra_files" in ws and ws["extra_files"] is not None:
                _validate_extra_files_paths(ws["extra_files"], rel_display, errors)
            watch_paths = ws.get("watch_repo_paths")
            if watch_paths is not None:
                if not isinstance(watch_paths, list) or not all(_is_non_empty_str(p) for p in watch_paths):
                    errors.append(f"{rel_display}: workspace.watch_repo_paths must be a list of non-empty strings")

    steps = data.get("steps")
    if not isinstance(steps, list) or not steps:
        errors.append(f"{rel_display}: 'steps' must be a non-empty list")
    else:
        for sidx, step in enumerate(steps):
            sctx = f"{rel_display}.steps[{sidx}]"
            if not isinstance(step, dict):
                errors.append(f"{sctx} must be an object")
                continue
            if not _is_non_empty_str(step.get("name")):
                errors.append(f"{sctx}: 'name' must be a non-empty string")
            stype = step.get("type")
            if stype not in VALID_STEP_TYPES:
                errors.append(f"{sctx}: invalid step type '{stype}' (expected one of {sorted(VALID_STEP_TYPES)})")
                continue

            if stype == "exec":
                if not _is_non_empty_str(step.get("executable")):
                    errors.append(f"{sctx}: 'exec' step requires 'executable'")
                if "args" in step and not isinstance(step["args"], list):
                    errors.append(f"{sctx}: 'args' must be a list")
            elif stype == "driver_session":
                if "enable_runtime_host" in step and not isinstance(step["enable_runtime_host"], bool):
                    errors.append(f"{sctx}: 'enable_runtime_host' must be a boolean")
                if "runtime_host_exe" in step and step["runtime_host_exe"] is not None and not _is_non_empty_str(step["runtime_host_exe"]):
                    errors.append(f"{sctx}: 'runtime_host_exe' must be a non-empty string or null")
                actions = step.get("actions")
                if not isinstance(actions, list) or not actions:
                    errors.append(f"{sctx}: 'driver_session' step requires non-empty 'actions' list")
                else:
                    for aidx, act in enumerate(actions):
                        if not isinstance(act, dict) or not _is_non_empty_str(act.get("action")):
                            errors.append(f"{sctx}.actions[{aidx}]: must be an object with non-empty 'action'")
                        elif act["action"] not in VALID_DRIVER_ACTIONS:
                            errors.append(
                                f"{sctx}.actions[{aidx}]: unknown driver action '{act['action']}'"
                            )
            elif stype == "python_check":
                has_code = _is_non_empty_str(step.get("code"))
                has_script = _is_non_empty_str(step.get("script"))
                if not has_code and not has_script:
                    errors.append(f"{sctx}: 'python_check' step requires 'code' or 'script'")
                if has_script:
                    script_raw = step["script"]
                    if "${" not in script_raw:
                        resolved = resolve_fixture_or_repo_path(
                            script_raw, studio_root, e2e_root, manifest_path.parent
                        )
                        if resolved is None or not resolved.is_file():
                            errors.append(f"{sctx}: python_check script not found: {script_raw}")
            elif stype == "file_assert":
                if not isinstance(step.get("assertions"), list) or not step["assertions"]:
                    errors.append(f"{sctx}: 'file_assert' step requires non-empty 'assertions' list")

            if "timeout_sec" in step:
                step_timeout = step["timeout_sec"]
                if (
                    not isinstance(step_timeout, (int, float))
                    or isinstance(step_timeout, bool)
                    or step_timeout <= 0
                ):
                    errors.append(f"{sctx}: 'timeout_sec' must be a positive number")

            for skey in SHORTHAND_ASSERTION_KEYS:
                if skey in step:
                    if stype == "file_assert":
                        errors.append(f"{sctx}: '{skey}' is not supported on 'file_assert' steps")
                        continue
                    svals = step[skey]
                    if not isinstance(svals, list) or not svals or not all(_is_non_empty_str(v) for v in svals):
                        errors.append(f"{sctx}: '{skey}' must be a non-empty list of non-empty strings")

            if "assertions" in step and step["assertions"] is not None:
                _validate_assertions_list(step["assertions"], sctx, errors)

    if "assertions" in data and data["assertions"] is not None:
        _validate_assertions_list(data["assertions"], rel_display, errors)

    return data, errors
