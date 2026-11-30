from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path


def _load_state(path_str: str) -> dict:
    p = Path(path_str)
    if not p.is_file():
        raise FileNotFoundError(f"Missing driver state JSON: {p}")
    return json.loads(p.read_text(encoding="utf-8"))


def _check_no_console_errors(state: dict, allow_error: bool = False) -> None:
    bad_severities = ("fatal",) if allow_error else ("error", "fatal")
    for entry in state.get("console_entries") or []:
        sev = str(entry.get("severity", "")).lower()
        msg = str(entry.get("message", ""))
        if sev in bad_severities:
            raise AssertionError(f"Unexpected console {sev}: {msg}")


def _check_rgba(stats: dict, label: str, expected_width: int | None, min_colors: int, min_non_black: int) -> None:
    if not isinstance(stats, dict):
        raise AssertionError(f"Missing RGBA stats object '{label}'")
    if expected_width is not None:
        w = int(stats.get("width", 0))
        if w != expected_width:
            raise AssertionError(f"{label}.width == {w}, expected {expected_width}")
    colors = int(stats.get("distinct_colors_sampled", 0))
    if colors <= min_colors:
        raise AssertionError(f"{label}.distinct_colors_sampled == {colors} <= {min_colors}")
    non_black = int(stats.get("non_black_pixels_sampled", 0))
    if non_black <= min_non_black:
        raise AssertionError(f"{label}.non_black_pixels_sampled == {non_black} <= {min_non_black}")


def _check_keybindings_json(ws: Path, rel_path: str, expect_preset: str) -> None:
    kb_path = ws / rel_path
    if not kb_path.is_file():
        raise FileNotFoundError(f"Missing keybindings file: {kb_path}")
    raw = kb_path.read_text(encoding="utf-8")
    parsed = json.loads(raw)
    if not isinstance(parsed, dict):
        raise AssertionError(f"Expected JSON object in {kb_path}, got {type(parsed).__name__}")
    if expect_preset and expect_preset.lower() not in raw.lower():
        raise AssertionError(f"Expected preset '{expect_preset}' in {kb_path}, got: {raw}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--mode",
        required=True,
        choices=["rgba_stats", "f_focus_delta", "keybinding_corrupt_recovery", "keybinding_blender_nav"],
    )
    parser.add_argument("--state", required=True)
    parser.add_argument("--var", default="rgba")
    parser.add_argument("--expected-width", type=int, default=None)
    parser.add_argument("--min-colors", type=int, default=16)
    parser.add_argument("--min-non-black", type=int, default=100)
    parser.add_argument("--keybindings", default="")
    parser.add_argument("--expect-preset", default="")
    parser.add_argument("--no-console-errors", action="store_true")
    args = parser.parse_args()

    state = _load_state(args.state)
    v = state.get("variables") or {}
    ws = Path(os.environ.get("AERO_WORKSPACE", "."))

    if args.mode == "rgba_stats":
        _check_rgba(v.get(args.var), args.var, args.expected_width, args.min_colors, args.min_non_black)
        if args.no_console_errors:
            _check_no_console_errors(state)

    elif args.mode in ("f_focus_delta", "keybinding_corrupt_recovery"):
        before_f = v.get("before_f") or {}
        after_f = v.get("after_f") or {}
        h_before = str(before_f.get("fnv1a_hash", ""))
        h_after = str(after_f.get("fnv1a_hash", ""))
        if not h_before or not h_after or h_before == h_after:
            raise AssertionError(f"Expected 'F' focus to change render hash: before={h_before!r}, after={h_after!r}")
        _check_rgba(after_f, "after_f", args.expected_width, args.min_colors, args.min_non_black)
        if args.keybindings:
            _check_keybindings_json(ws, args.keybindings, args.expect_preset)
        if args.no_console_errors:
            _check_no_console_errors(state)

    elif args.mode == "keybinding_blender_nav":
        before_mmb = v.get("before_mmb") or {}
        after_mmb = v.get("after_mmb") or {}
        hm0 = str(before_mmb.get("fnv1a_hash", ""))
        hm1 = str(after_mmb.get("fnv1a_hash", ""))
        if not hm0 or not hm1 or hm0 == hm1:
            raise AssertionError(f"Expected Blender MMB drag to change render hash: before={hm0!r}, after={hm1!r}")

        before_f = v.get("before_f") or {}
        after_f = v.get("after_f") or {}
        hf0 = str(before_f.get("fnv1a_hash", ""))
        hf1 = str(after_f.get("fnv1a_hash", ""))
        if not hf0 or not hf1 or hf0 == hf1:
            raise AssertionError(f"Expected 'F' focus to change render hash: before={hf0!r}, after={hf1!r}")

        _check_rgba(after_f, "after_f", args.expected_width, args.min_colors, args.min_non_black)
        if args.keybindings:
            _check_keybindings_json(ws, args.keybindings, args.expect_preset)
        if args.no_console_errors:
            _check_no_console_errors(state)

    print(f"[PASS] verify_area1_2_state mode={args.mode}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
