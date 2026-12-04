from __future__ import annotations

import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any

from visual_checks import evaluate_bmp_diff, evaluate_bmp_visual_check
from workspace import IsolatedWorkspace


def resolve_placeholders(value: Any, vars_map: dict[str, str]) -> Any:
    if isinstance(value, str):
        out = value
        for k, v in vars_map.items():
            out = out.replace(f"${{{k}}}", v)
        return out
    if isinstance(value, list):
        return [resolve_placeholders(item, vars_map) for item in value]
    if isinstance(value, dict):
        return {k: resolve_placeholders(v, vars_map) for k, v in value.items()}
    return value


def extract_json_path(data: Any, path_expr: str | None) -> tuple[bool, Any]:
    if not path_expr:
        return True, data
    cur = data
    tokens = re.findall(r"[^.\[\]]+|\[\d+\]", path_expr)
    for tok in tokens:
        if tok.startswith("[") and tok.endswith("]"):
            idx = int(tok[1:-1])
            if not isinstance(cur, list) or idx < 0 or idx >= len(cur):
                return False, None
            cur = cur[idx]
        else:
            if not isinstance(cur, dict) or tok not in cur:
                return False, None
            cur = cur[tok]
    return True, cur


def _resolve_fs_path(raw_path: str, ws_dir: Path, vars_map: dict[str, str]) -> Path:
    resolved_str = resolve_placeholders(raw_path, vars_map)
    p = Path(resolved_str)
    if p.is_absolute():
        return p
    return ws_dir / p


def _resolve_layout_node(last_state: dict[str, Any], target: str) -> dict[str, Any] | None:
    ui_layout = extract_json_path(last_state, "state.ui_layout")[1]
    if not isinstance(ui_layout, dict):
        ui_layout = extract_json_path(last_state, "queries.ui_layout")[1]
    if not isinstance(ui_layout, dict):
        return None
    for bucket in ("slots", "legacy_panes", "chrome"):
        sub = ui_layout.get(bucket)
        if isinstance(sub, dict) and target in sub and isinstance(sub[target], dict):
            return sub[target]
    found, val = extract_json_path(last_state, target)
    if found and isinstance(val, dict):
        return val
    return None


def _rects_overlap(a: dict[str, Any], b: dict[str, Any], tol: float = 1.0) -> bool:
    ax0, ay0 = float(a.get("x", 0.0)), float(a.get("y", 0.0))
    ax1, ay1 = ax0 + float(a.get("width", 0.0)), ay0 + float(a.get("height", 0.0))
    bx0, by0 = float(b.get("x", 0.0)), float(b.get("y", 0.0))
    bx1, by1 = bx0 + float(b.get("width", 0.0)), by0 + float(b.get("height", 0.0))
    return (ax0 + tol < bx1) and (bx0 + tol < ax1) and (ay0 + tol < by1) and (by0 + tol < ay1)


def evaluate_assertion(
    spec: dict[str, Any],
    ws: IsolatedWorkspace,
    vars_map: dict[str, str],
    stdout_text: str = "",
    stderr_text: str = "",
    last_state: dict[str, Any] | None = None,
    last_exit_code: int | None = None,
) -> list[str]:
    atype = spec["type"]
    failures: list[str] = []

    def _values_list(s: dict[str, Any]) -> list[str]:
        if "values" in s and isinstance(s["values"], list):
            return [str(resolve_placeholders(v, vars_map)) for v in s["values"]]
        if "value" in s:
            return [str(resolve_placeholders(s["value"], vars_map))]
        if "pattern" in s:
            return [str(resolve_placeholders(s["pattern"], vars_map))]
        return []

    if atype == "exit_code":
        expected_codes = spec.get("expected_codes")
        if expected_codes is None:
            expected_codes = [int(spec["expected"])]
        if last_exit_code is None or last_exit_code not in expected_codes:
            failures.append(f"exit_code failed: got {last_exit_code}, expected {expected_codes}")

    elif atype == "stdout_contains":
        for needle in _values_list(spec):
            if needle not in stdout_text:
                failures.append(f"stdout_contains failed: '{needle}' not found in stdout")

    elif atype == "stdout_not_contains":
        for needle in _values_list(spec):
            if needle in stdout_text:
                failures.append(f"stdout_not_contains failed: unexpected '{needle}' found in stdout")

    elif atype == "stdout_regex":
        for pat in _values_list(spec):
            if re.search(pat, stdout_text, re.MULTILINE) is None:
                failures.append(f"stdout_regex failed: pattern /{pat}/ did not match stdout")

    elif atype == "stderr_contains":
        for needle in _values_list(spec):
            if needle not in stderr_text:
                failures.append(f"stderr_contains failed: '{needle}' not found in stderr")

    elif atype == "stderr_not_contains":
        for needle in _values_list(spec):
            if needle in stderr_text:
                failures.append(f"stderr_not_contains failed: unexpected '{needle}' found in stderr")

    elif atype == "file_exists":
        raw_paths = spec.get("paths") or [spec["path"]]
        for rp in raw_paths:
            target = _resolve_fs_path(str(rp), ws.ws_dir, vars_map)
            if not target.exists():
                failures.append(f"file_exists failed: missing '{target}'")

    elif atype == "file_not_exists":
        raw_paths = spec.get("paths") or [spec["path"]]
        for rp in raw_paths:
            target = _resolve_fs_path(str(rp), ws.ws_dir, vars_map)
            if target.exists():
                failures.append(f"file_not_exists failed: unexpected path exists '{target}'")

    elif atype == "bytes_min_size":
        raw_paths = spec.get("paths") or [spec["path"]]
        min_bytes = int(spec["min_bytes"])
        for rp in raw_paths:
            target = _resolve_fs_path(str(rp), ws.ws_dir, vars_map)
            if not target.is_file():
                failures.append(f"bytes_min_size failed: file not found '{target}'")
            else:
                sz = target.stat().st_size
                if sz < min_bytes:
                    failures.append(f"bytes_min_size failed: '{target}' size {sz} < {min_bytes}")

    elif atype in {"text_contains", "text_not_contains"}:
        target = _resolve_fs_path(str(spec["path"]), ws.ws_dir, vars_map)
        if not target.is_file():
            failures.append(f"{atype} failed: file not found '{target}'")
        else:
            content = target.read_text(encoding="utf-8", errors="replace")
            for needle in _values_list(spec):
                if atype == "text_contains" and needle not in content:
                    failures.append(f"text_contains failed: '{needle}' not in '{target}'")
                elif atype == "text_not_contains" and needle in content:
                    failures.append(f"text_not_contains failed: unexpected '{needle}' in '{target}'")

    elif atype == "xml_utf8_valid":
        raw_paths = spec.get("paths") or [spec["path"]]
        for rp in raw_paths:
            target = _resolve_fs_path(str(rp), ws.ws_dir, vars_map)
            if not target.is_file():
                failures.append(f"xml_utf8_valid failed: file not found '{target}'")
            else:
                try:
                    raw_text = target.read_text(encoding="utf-8")
                    ET.fromstring(raw_text)
                except Exception as exc:
                    failures.append(f"xml_utf8_valid failed for '{target}': {exc}")

    elif atype == "json_match":
        target = _resolve_fs_path(str(spec["path"]), ws.ws_dir, vars_map)
        if not target.is_file():
            failures.append(f"json_match failed: file not found '{target}'")
        else:
            try:
                parsed = json.loads(target.read_text(encoding="utf-8"))
            except Exception as exc:
                failures.append(f"json_match failed: invalid JSON in '{target}': {exc}")
                return failures
            jpath = spec.get("json_path")
            found, val = extract_json_path(parsed, jpath)
            has_value_checks = any(k in spec for k in ("equals", "contains", "min_length"))
            if "exists" in spec:
                want_exists = bool(spec["exists"])
                if found != want_exists:
                    failures.append(
                        f"json_match exists failed for '{target}' path '{jpath}': got exists={found}, expected {want_exists}"
                    )
            elif not found:
                failures.append(f"json_match failed: json_path '{jpath}' not found in '{target}'")

            if found and has_value_checks:
                if "equals" in spec:
                    expected = resolve_placeholders(spec["equals"], vars_map)
                    if val != expected:
                        failures.append(
                            f"json_match equals failed for '{target}' ({jpath}): got {val!r}, expected {expected!r}"
                        )
                if "contains" in spec:
                    needle = resolve_placeholders(spec["contains"], vars_map)
                    if isinstance(val, list):
                        if needle not in val:
                            failures.append(f"json_match contains failed ({jpath}): {needle!r} not in {val!r}")
                    elif str(needle) not in str(val):
                        failures.append(f"json_match contains failed ({jpath}): {needle!r} not in {val!r}")
                if "min_length" in spec:
                    min_len = int(spec["min_length"])
                    try:
                        actual_len = len(val)
                        if actual_len < min_len:
                            failures.append(f"json_match min_length failed ({jpath}): {actual_len} < {min_len}")
                    except TypeError:
                        failures.append(f"json_match min_length failed ({jpath}): value has no length: {val!r}")

    elif atype in {"state_equals", "state_contains"}:
        if last_state is None:
            failures.append(f"{atype} failed: no driver_session state captured")
            return failures
        jpath = spec.get("json_path") or spec.get("path")
        found, val = extract_json_path(last_state, jpath)
        if not found:
            failures.append(f"{atype} failed: json_path '{jpath}' not found in driver state")
            return failures
        if atype == "state_equals":
            expected = resolve_placeholders(
                spec.get("expected", spec.get("equals", spec.get("value"))), vars_map
            )
            if val != expected:
                failures.append(f"state_equals failed ({jpath}): got {val!r}, expected {expected!r}")
        else:
            needle = resolve_placeholders(
                spec.get("expected", spec.get("contains", spec.get("value"))), vars_map
            )
            if isinstance(val, list):
                if needle not in val:
                    failures.append(f"state_contains failed ({jpath}): {needle!r} not in {val!r}")
            elif isinstance(val, dict):
                if str(needle) not in val:
                    failures.append(f"state_contains failed ({jpath}): key '{needle}' not in {list(val.keys())}")
            elif str(needle) not in str(val):
                failures.append(f"state_contains failed ({jpath}): {needle!r} not in {val!r}")

    elif atype == "layout_bounds":
        if last_state is None:
            return ["layout_bounds failed: no driver_session state captured"]
        target = str(spec["target"])
        node = _resolve_layout_node(last_state, target)
        if node is None:
            return [f"layout_bounds failed: layout target '{target}' not found in ui_layout"]

        if "found" in spec and bool(node.get("found")) != bool(spec["found"]):
            failures.append(f"layout_bounds '{target}': found={node.get('found')} != {spec['found']}")
        if "visible" in spec and bool(node.get("visible")) != bool(spec["visible"]):
            failures.append(f"layout_bounds '{target}': visible={node.get('visible')} != {spec['visible']}")
        if "min_width" in spec and float(node.get("width", 0.0)) < float(spec["min_width"]):
            failures.append(f"layout_bounds '{target}': width {node.get('width')} < {spec['min_width']}")
        if "max_width" in spec and float(node.get("width", 0.0)) > float(spec["max_width"]):
            failures.append(f"layout_bounds '{target}': width {node.get('width')} > {spec['max_width']}")
        if "min_height" in spec and float(node.get("height", 0.0)) < float(spec["min_height"]):
            failures.append(f"layout_bounds '{target}': height {node.get('height')} < {spec['min_height']}")
        if "max_height" in spec and float(node.get("height", 0.0)) > float(spec["max_height"]):
            failures.append(f"layout_bounds '{target}': height {node.get('height')} > {spec['max_height']}")
        if "min_x" in spec and float(node.get("x", 0.0)) < float(spec["min_x"]):
            failures.append(f"layout_bounds '{target}': x {node.get('x')} < {spec['min_x']}")
        if "min_y" in spec and float(node.get("y", 0.0)) < float(spec["min_y"]):
            failures.append(f"layout_bounds '{target}': y {node.get('y')} < {spec['min_y']}")
        if spec.get("within_window"):
            win = extract_json_path(last_state, "state.ui_layout.window")[1] or {}
            ww = float(win.get("width", 1440.0))
            wh = float(win.get("height", 860.0))
            nx, ny = float(node.get("x", 0.0)), float(node.get("y", 0.0))
            nw, nh = float(node.get("width", 0.0)), float(node.get("height", 0.0))
            if nx < -1.0 or ny < -1.0 or nx + nw > ww + 1.0 or ny + nh > wh + 1.0:
                failures.append(
                    f"layout_bounds '{target}': rect ({nx},{ny},{nw},{nh}) exceeds window ({ww}x{wh})"
                )
        for other_name in spec.get("no_overlap_with") or []:
            other = _resolve_layout_node(last_state, str(other_name))
            if other and other.get("visible") and node.get("visible") and _rects_overlap(node, other):
                failures.append(f"layout_bounds '{target}': overlaps '{other_name}'")

    elif atype == "ui_tree":
        if last_state is None:
            return ["ui_tree failed: no driver_session state captured"]
        ui_layout = extract_json_path(last_state, "state.ui_layout")[1]
        if not isinstance(ui_layout, dict):
            return ["ui_tree failed: state.ui_layout missing"]
        dock_spec = str(ui_layout.get("dock_layout_spec") or ui_layout.get("full_layout_spec") or "")

        for name in spec.get("required_visible") or []:
            node = _resolve_layout_node(last_state, str(name))
            if not node or not node.get("visible"):
                failures.append(f"ui_tree: '{name}' is not visible")
        for name in spec.get("required_found") or []:
            node = _resolve_layout_node(last_state, str(name))
            if not node or not node.get("found"):
                failures.append(f"ui_tree: '{name}' not found")
        for name in spec.get("required_absent_in_dock") or []:
            legacy = (ui_layout.get("legacy_panes") or {}).get(str(name))
            if isinstance(legacy, dict) and legacy.get("in_dock_spec"):
                failures.append(f"ui_tree: deprecated pane '{name}' still present in dock_layout_spec")
        for tok in spec.get("dock_contains") or []:
            if str(tok) not in dock_spec:
                failures.append(f"ui_tree: '{tok}' not found in dock_layout_spec")
        for tok in spec.get("dock_not_contains") or []:
            if str(tok) in dock_spec:
                failures.append(f"ui_tree: unexpected '{tok}' found in dock_layout_spec")
        if "active_center_pane" in spec:
            actual = ui_layout.get("active_center_pane_id")
            if actual != spec["active_center_pane"]:
                failures.append(f"ui_tree: active_center_pane '{actual}' != '{spec['active_center_pane']}'")

    elif atype == "bmp_visual_check":
        target = _resolve_fs_path(str(spec["path"]), ws.ws_dir, vars_map)
        failures.extend(evaluate_bmp_visual_check(target, spec["checks"]))

    elif atype == "bmp_diff":
        pa = _resolve_fs_path(str(spec["path_a"]), ws.ws_dir, vars_map)
        pb = _resolve_fs_path(str(spec["path_b"]), ws.ws_dir, vars_map)
        failures.extend(evaluate_bmp_diff(pa, pb, spec))

    elif atype == "file_not_modified_in_repo":
        repo_paths = [str(resolve_placeholders(p, vars_map)) for p in spec["paths"]]
        failures.extend(ws.verify_repo_paths_unmodified(repo_paths))

    return failures
