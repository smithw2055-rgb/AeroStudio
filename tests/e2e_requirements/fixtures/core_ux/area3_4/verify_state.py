from __future__ import annotations

import json
import os
import struct
import sys
from pathlib import Path


def _load_state(path: str) -> dict:
    return json.loads(Path(path).read_text(encoding="utf-8"))


def _vars(state: dict) -> dict:
    return state.get("variables") or {}


def _check_no_console_errors(state: dict) -> None:
    errs = [
        e for e in (state.get("console_entries") or [])
        if str(e.get("severity", "")).lower() == "error"
    ]
    assert not errs, f"Unexpected console Error entries: {errs}"


def _verify_athm_file(path: Path) -> None:
    assert path.is_file(), f"Missing thumbnail file: {path}"
    data = path.read_bytes()
    assert len(data) >= 16400, f"Thumbnail {path.name} too small: {len(data)} bytes"
    magic, w, h, ch = struct.unpack("<4sIII", data[:16])
    assert magic == b"ATHM", f"Invalid ATHM magic in {path.name}: {magic!r}"
    assert (w, h, ch) == (64, 64, 4), f"Unexpected dims in {path.name}: {(w, h, ch)}"


def main() -> int:
    if len(sys.argv) < 3:
        print("Usage: verify_state.py <mode> <state_json> [extra...]", file=sys.stderr)
        return 2

    mode = sys.argv[1]
    state = _load_state(sys.argv[2])
    v = _vars(state)
    ws = Path(os.environ.get("AERO_WORKSPACE", "."))

    if mode == "no_console_errors":
        _check_no_console_errors(state)

    elif mode == "viewport_orbit_zoom_snap":
        assert state.get("viewport_draw_calls", 0) >= 1, "viewport_draw_calls < 1"
        init_h = v["initial_rgba"]["fnv1a_hash"]
        orbit_h = v["after_orbit_rgba"]["fnv1a_hash"]
        zoom_h = v["after_zoom_rgba"]["fnv1a_hash"]
        snap_h = v["after_snap_rgba"]["fnv1a_hash"]
        final_nb = v["final_rgba"]["non_black_pixels_sampled"]
        assert final_nb > 100, f"final_rgba non_black_pixels_sampled too low: {final_nb}"
        assert init_h != orbit_h, f"Orbit did not change viewport render: {init_h}"
        assert orbit_h != zoom_h, f"Wheel zoom did not change viewport render: {zoom_h}"
        assert zoom_h != snap_h, f"Camera snap did not change viewport render: {snap_h}"

    elif mode == "viewport_shading_modes":
        assert state.get("viewport_draw_calls", 0) >= 1, "viewport_draw_calls < 1"
        hashes = {
            v["lit"]["fnv1a_hash"],
            v["unlit"]["fnv1a_hash"],
            v["wireframe"]["fnv1a_hash"],
            v["normals"]["fnv1a_hash"],
            v["entity_id"]["fnv1a_hash"],
        }
        assert len(hashes) >= 4, f"Expected >=4 distinct shading hashes, got {len(hashes)}: {hashes}"
        assert v["ortho2d"]["non_black_pixels_sampled"] > 100

    elif mode == "viewport_fly_hash_diff":
        b = v["before_fly"]["fnv1a_hash"]
        a = v["after_fly"]["fnv1a_hash"]
        assert b != a, f"Hold-RMB WASD/QE fly did not change render hash: {b}"

    elif mode == "viewport_pan_hash_diff":
        b = v["before_pan"]["fnv1a_hash"]
        a = v["after_pan"]["fnv1a_hash"]
        assert b != a, f"MMB pan did not change render hash: {b}"

    elif mode == "viewport_bookmarks":
        saved = v["bm1_saved"]["fnv1a_hash"]
        moved = v["moved_away"]["fnv1a_hash"]
        restored = v["bm1_restored"]["fnv1a_hash"]
        assert saved != moved, "Moving camera did not change render hash"
        assert saved == restored, f"Bookmark 1 restore hash mismatch: saved={saved}, restored={restored}"

    elif mode == "viewport_single_rmb_menu":
        b = v["before_rmb"]["fnv1a_hash"]
        a = v["after_single_rmb"]["fnv1a_hash"]
        assert b != a, f"Single-RMB click did not open context menu (hash unchanged: {b})"

    elif mode == "viewport_unset_bookmark":
        _check_no_console_errors(state)
        init_h = v["initial"]["fnv1a_hash"]
        unset_h = v["after_unset_9"]["fnv1a_hash"]
        moved_h = v["moved"]["fnv1a_hash"]
        recall_h = v["after_recall_2"]["fnv1a_hash"]
        assert init_h == unset_h, f"Unset bookmark 9 modified view: {init_h} != {unset_h}"
        assert init_h != moved_h, "Fly did not change view"
        assert init_h == recall_h, f"Bookmark 2 recall mismatch: {init_h} != {recall_h}"

    elif mode == "viewport_locked_excluded":
        sel = state.get("selected_entity_ids") or []
        assert 2 not in sel, f"Locked entity 2 must not be selected by box-select: {sel}"
        assert 3 in sel, f"Unlocked entity 3 should be selected by box-select: {sel}"

    elif mode == "viewport_rmb_drag_no_menu":
        after_drag = v["after_rmb_drag"]["fnv1a_hash"]
        after_esc = v["after_escape"]["fnv1a_hash"]
        assert after_drag == after_esc, (
            f"RMB drag unexpectedly opened context menu (Escape changed pixels: {after_drag} -> {after_esc})"
        )

    elif mode == "thumbs_baked":
        min_count = int(sys.argv[3]) if len(sys.argv) > 3 else 4
        assert v["rows_after"] > v["rows_before"], (
            f"AssetRowCount did not increase: {v['rows_before']} -> {v['rows_after']}"
        )
        mats = list((ws / "materials").glob("NewMaterial*.amat"))
        scripts = list((ws / "scripts").glob("NewBehaviour*.rs"))
        assert mats, "No NewMaterial*.amat created in workspace"
        assert scripts, "No NewBehaviour*.rs created in workspace"
        thumbs = list((ws / ".aerocache" / "thumbs").glob("*.rgba"))
        assert len(thumbs) >= min_count, f"Expected >= {min_count} thumbnails, found {len(thumbs)}"
        for t in thumbs:
            _verify_athm_file(t)

    elif mode == "thumbs_corrupt_recovered":
        _check_no_console_errors(state)
        assert v["after_recovery"]["non_black_pixels_sampled"] > 100
        thumbs_dir = ws / ".aerocache" / "thumbs"
        _verify_athm_file(thumbs_dir / "11111111-1111-4000-8000-000000000001.rgba")
        _verify_athm_file(thumbs_dir / "11111111-1111-4000-8000-000000000002.rgba")

    elif mode == "cross_panel_dnd":
        _check_no_console_errors(state)
        spawn = v["after_spawn_dnd"]
        assert spawn["entity_count"] == 6, f"Expected entity_count=6 after prefab drop, got {spawn['entity_count']}"
        before_h = v["before_mat_dnd"]["fnv1a_hash"]
        after_h = v["after_mat_dnd"]["fnv1a_hash"]
        assert before_h != after_h, f"Material-to-Inspector DnD did not change render hash: {before_h}"
        assert v["after_mat_dnd"]["non_black_pixels_sampled"] > 100
        reparent = v["after_outliner_dnd"]
        ent5 = [e for e in reparent.get("entities", []) if e.get("id") == 5]
        assert ent5 and ent5[0].get("parent") == 3, (
            f"Outliner DnD reparent did not set entity 5 parent=3: {ent5}"
        )

    elif mode == "zero_area_box_select":
        _check_no_console_errors(state)
        sel0 = state.get("selected_entity_ids") or []
        assert sel0 in ([], [1]), (
            f"Zero-area drag in sky must keep selection empty or unchanged [1], got {sel0}"
        )
        assert 2 not in sel0, f"Zero-area drag in sky must not select entity 2: {sel0}"
        if len(sys.argv) > 3:
            state1 = _load_state(sys.argv[3])
            _check_no_console_errors(state1)
            sel1 = state1.get("selected_entity_ids") or []
            assert 2 in sel1, f"Inverted rect box-select did not select entity 2: {sel1}"

    else:
        print(f"Unknown mode: {mode}", file=sys.stderr)
        return 2

    print(f"[verify_state] PASS mode={mode}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
