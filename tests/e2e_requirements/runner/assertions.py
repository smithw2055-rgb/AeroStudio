from __future__ import annotations

import json
import re
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import Any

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
    # Support dot-separated keys and [idx] array indices, e.g. action_results[0].ok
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


def evaluate_assertion(
    spec: dict[str, Any],
    ws: IsolatedWorkspace,
    vars_map: dict[str, str],
    stdout_text: str = "",
    stderr_text: str = "",
    last_state: dict[str, Any] | None = None,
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

    if atype == "stdout_contains":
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
            failures.append(f"{atype} failed: no headless_session state captured")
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

    elif atype == "file_not_modified_in_repo":
        repo_paths = [str(resolve_placeholders(p, vars_map)) for p in spec["paths"]]
        failures.extend(ws.verify_repo_paths_unmodified(repo_paths))

    return failures
