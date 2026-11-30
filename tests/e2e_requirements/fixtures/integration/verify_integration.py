from __future__ import annotations

import argparse
import json
import os
import re
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def _load_state(path: str) -> dict:
    p = Path(path)
    if not p.is_file():
        raise FileNotFoundError(f"Missing driver state JSON: {p}")
    return json.loads(p.read_text(encoding="utf-8"))


def _check_no_console_errors(state: dict) -> None:
    errs = [
        e
        for e in (state.get("console_entries") or [])
        if str(e.get("severity", "")).lower() in ("error", "fatal")
    ]
    assert not errs, f"Unexpected console Error/Fatal entries: {errs}"


def _verify_athm_file(path: Path) -> None:
    assert path.is_file(), f"Missing thumbnail file: {path}"
    data = path.read_bytes()
    assert len(data) >= 16400, f"Thumbnail {path.name} too small: {len(data)} bytes"
    magic, w, h, ch = struct.unpack("<4sIII", data[:16])
    assert magic == b"ATHM", f"Invalid ATHM magic in {path.name}: {magic!r}"
    assert (w, h, ch) == (64, 64, 4), f"Unexpected dims in {path.name}: {(w, h, ch)}"


def main() -> int:
    parser = argparse.ArgumentParser(description="Milestone 5 E2E integration verification helper")
    parser.add_argument("--mode", required=True)
    parser.add_argument("--state", required=True)
    parser.add_argument("--state2", default="")
    args = parser.parse_args()

    ws = Path(os.environ.get("AERO_WORKSPACE", ".")).resolve()
    state = _load_state(args.state)
    v = state.get("variables") or {}
    m = args.mode

    if m == "no_console_errors":
        _check_no_console_errors(state)

    elif m == "t4_playground":
        _check_no_console_errors(state)
        plugins = state.get("plugins") or {}
        assert int(plugins.get("menu_item_count", 0)) >= 1, f"Expected menu_item_count>=1: {plugins}"
        assert int(plugins.get("custom_editor_count", 0)) >= 1, f"Expected custom_editor_count>=1: {plugins}"
        assert int(plugins.get("editor_pane_count", 0)) >= 1, f"Expected editor_pane_count>=1: {plugins}"
        before_cnt = int((v.get("before") or {}).get("entity_count", 0))
        after_ring_cnt = int((v.get("after_ring") or {}).get("entity_count", 0))
        after_undo_cnt = int((v.get("after_undo") or {}).get("entity_count", 0))
        after_redo_cnt = int((v.get("after_redo") or {}).get("entity_count", 0))
        assert after_ring_cnt > before_cnt, f"Spawn Ring did not add entities: {before_cnt} -> {after_ring_cnt}"
        assert after_undo_cnt == before_cnt, f"Single-step BatchCompositeCommand Undo failed: {after_undo_cnt} != {before_cnt}"
        assert after_redo_cnt == after_ring_cnt, f"Redo failed: {after_redo_cnt} != {after_ring_cnt}"
        bef_rgba = v.get("before_ring") or {}
        aft_rgba = v.get("after_ring_rgba") or {}
        assert bef_rgba.get("fnv1a_hash") and aft_rgba.get("fnv1a_hash"), (bef_rgba, aft_rgba)
        assert bef_rgba.get("fnv1a_hash") != aft_rgba.get("fnv1a_hash"), "Ring spawn did not change viewport render"
        assert int(aft_rgba.get("non_black_pixels_sampled", 0)) > 100, aft_rgba

    elif m == "t4_platformer_2d":
        _check_no_console_errors(state)
        imp = ws / "textures" / "PlatformTiles.png.import"
        assert imp.is_file(), f"Missing {imp}"
        imp_txt = imp.read_text(encoding="utf-8")
        assert "@aero-spritesheet" in imp_txt, imp_txt
        assert "slice name=" in imp_txt, imp_txt
        assert "guid=66666666-1111-4000-8000-000000000030" in imp_txt, imp_txt
        thumbs = list((ws / ".aerocache" / "thumbs").glob("*.rgba"))
        assert thumbs, "No thumbnails baked in .aerocache/thumbs/"
        for t in thumbs:
            _verify_athm_file(t)
        scene_txt = (ws / "scenes" / "Level1.ascene").read_text(encoding="utf-8")
        cell_match = re.search(r"tilemap2d\.cells=([0-9,]+)", scene_txt)
        assert cell_match, f"Missing tilemap2d.cells in Level1.ascene"
        cells = [int(x) for x in cell_match.group(1).split(",")]
        assert len(cells) == 16, f"Expected 16 cells (8x2) in Level1.ascene, got {len(cells)}: {cells}"
        assert cells[1 * 8 + 4] == 3, f"Expected tile stamp 3 at (4,1) [cells[12]] in Level1.ascene cells: {cells}"
        assert cells[0] == 1, f"Expected erased-then-undone cell (0,0) [cells[0]] restored to 1 in Level1.ascene cells: {cells}"
        rgba = v.get("game_2d_rgba") or {}
        assert int(rgba.get("non_black_pixels_sampled", 0)) > 100, rgba
        assert int(rgba.get("distinct_colors_sampled", 0)) > 16, rgba

    elif m == "t4_safety_recovery":
        state2 = _load_state(args.state2)
        v2 = state2.get("variables") or {}
        c_broken = v.get("c_broken") or state.get("console_entries") or []
        broken_msgs = "\n".join(e.get("message", "") for e in c_broken)
        assert "MovedMat.amat" in broken_msgs, f"Expected MovedMat.amat diagnostic in Session 1: {broken_msgs}"
        scene_txt = (ws / "scenes" / "MovedRefs.ascene").read_text(encoding="utf-8")
        assert "materials/sub/MovedMat.amat" in scene_txt, scene_txt
        assert '"materials/MovedMat.amat"' not in scene_txt, scene_txt
        assert int((v.get("before_jump") or {}).get("entity_count", 0)) == 5, v.get("before_jump")
        assert int((v.get("after_jump") or {}).get("entity_count", 0)) == 3, v.get("after_jump")
        assert int((v2.get("restored") or {}).get("entity_count", 0)) == 3, v2.get("restored")
        _check_no_console_errors(state2)
        c_post = v2.get("c_post") or state2.get("console_entries") or []
        post_msgs = "\n".join(e.get("message", "") for e in c_post)
        assert "MovedMat.amat" not in post_msgs, f"Unexpected residual broken-link diagnostic: {post_msgs}"

    elif m == "t4_ux_dock_theme_rtl":
        _check_no_console_errors(state)
        assert v.get("v1_center") == "script", f"v1_center={v.get('v1_center')!r}"
        v1_up = str(v.get("v1_upgraded", ""))
        assert v1_up.startswith("aero-dock-v2:"), f"v1_upgraded={v1_up!r}"
        v2_file = (ws / ".aerocache" / "v2_saved.cfg")
        assert v2_file.is_file(), f"Missing {v2_file}"
        assert v2_file.read_text(encoding="utf-8").startswith("aero-dock-v2:")
        p2d = str(v.get("p_2d", ""))
        ptall = str(v.get("p_tall", ""))
        assert p2d.startswith("aero-dock-v2:") and ptall.startswith("aero-dock-v2:")
        assert p2d != ptall, f"Presets 2D and Tall produced identical layouts: {p2d!r}"
        assert v.get("ar_flow") == "RightToLeft", f"ar_flow={v.get('ar_flow')!r}"
        after_ents = (v.get("after_rename") or {}).get("entities") or []
        assert len(after_ents) >= 2 and after_ents[1].get("name") == "TestCu", (
            f"PropertyGrid focus not preserved across tear-off/theme/RTL switches: {after_ents}"
        )
        hashes = [
            (v.get(k) or {}).get("fnv1a_hash")
            for k in ("rgba_midnight", "rgba_light", "rgba_hc", "ar_hc")
        ]
        assert all(hashes) and len(set(hashes)) >= 3, f"Expected distinct theme/RTL renders: {hashes}"
        assert int((v.get("ar_hc") or {}).get("non_black_pixels_sampled", 0)) > 100

    elif m == "t4_phase8_pbr":
        _check_no_console_errors(state)
        agraph_txt = (ws / "shaders" / "Neon.agraph").read_text(encoding="utf-8")
        node_lines = [ln for ln in agraph_txt.splitlines() if ln.startswith("shader_node ")]
        assert len(node_lines) >= 4, f"Expected >=4 shader_node lines in Neon.agraph, got {len(node_lines)}"
        amat_txt = (ws / "materials" / "StagePbr.amat").read_text(encoding="utf-8")
        assert 'custom_shader_graph="shaders/Neon.agraph"' in amat_txt, amat_txt
        m_met = float(re.search(r"^metallic=([0-9.-]+)", amat_txt, re.M).group(1))
        alb = [float(x) for x in re.search(r"^albedo=([0-9.,-]+)", amat_txt, re.M).group(1).split(",")]
        assert abs(m_met - 0.08) < 0.02, f"Expected metallic~0.08, got {m_met}"
        assert alb[0] > 0.85 and alb[1] < 0.30, f"Expected mutated red albedo, got {alb}"
        bef = v.get("before_pbr") or {}
        aft = v.get("after_pbr") or {}
        assert bef.get("fnv1a_hash") and aft.get("fnv1a_hash") and bef.get("fnv1a_hash") != aft.get("fnv1a_hash"), (
            f"Material cache hot-refresh did not change render hash: {bef} vs {aft}"
        )
        assert int(aft.get("non_black_pixels_sampled", 0)) > 100, aft
        aseq_txt = (ws / "animations" / "Mover.aseq").read_text(encoding="utf-8")
        keys = re.findall(r"^key\s+t=([0-9.-]+)\s+v=([0-9.-]+)\s+in=([0-9.-]+)\s+out=([0-9.-]+)", aseq_txt, re.M)
        assert len(keys) >= 4, f"Expected >=4 keyframes in Mover.aseq, got {len(keys)}"
        orig_tangents = {(0.0, 1.5), (0.0, 0.0), (-1.5, 0.0)}
        parsed_tangents = {(round(float(k[2]), 3), round(float(k[3]), 3)) for k in keys}
        assert not parsed_tangents.issubset(orig_tangents), f"Expected modified Bezier tangents, got {parsed_tangents}"
        xaml_path = ws / "ui" / "StageHud.xaml"
        xaml_txt = xaml_path.read_text(encoding="utf-8")
        assert "<!-- Preserved designer comment -->" in xaml_txt
        root = ET.fromstring(xaml_txt)
        sliders = [el for el in root.iter() if el.tag.endswith("Slider")]
        assert sliders, "Expected inserted <Slider> in StageHud.xaml"
        sw = float(sliders[0].attrib.get("Width", "0"))
        sh = float(sliders[0].attrib.get("Height", "0"))
        assert sw > 0 and sh > 0, f"Expected positive Slider bounds, got Width={sw}, Height={sh}"
        assert int((v.get("after_jump") or {}).get("entity_count", 0)) == 4, v.get("after_jump")

    elif m == "t4_sandbox_stress":
        abs_escape = Path("C:/Windows/Temp/aero_e2e_stress_escape.txt")
        escaped_abs = abs_escape.exists()
        try:
            assert not (ws.parent / "outside_stress_escape.txt").exists(), "Relative escape created in ws.parent"
            assert not (ws.parent.parent / "outside_stress_escape.txt").exists(), "Relative escape created in ws.parent.parent"
            assert not (ws / "canary_process_spawned.txt").exists(), "Host process canary file created"
            assert not escaped_abs, f"Absolute escape file created at {abs_escape}"

            act_res = state.get("action_results") or []
            assert len(act_res) >= 13, f"Expected >=13 action_results, got {len(act_res)}"
            assert act_res[5].get("budget_exceeded") is True, act_res[5]
            assert act_res[5].get("succeeded") is False, act_res[5]
            assert act_res[6].get("succeeded") is True, act_res[6]
            assert act_res[6].get("return_value") == "STRESS_SIBLING_OK", act_res[6]
            assert act_res[11].get("succeeded") is False, act_res[11]
            assert act_res[12].get("succeeded") is True, act_res[12]

            l1 = str(v.get("layout_v1", ""))
            l2 = str(v.get("layout_v2", ""))
            assert "stress_pane_v1" in l1, f"Expected stress_pane_v1 in layout_v1: {l1!r}"
            assert "stress_pane_v1" not in l2, f"Stale stress_pane_v1 leaked into layout_v2: {l2!r}"
            assert "stress_pane_v2" in l2, f"Expected stress_pane_v2 in layout_v2: {l2!r}"
        finally:
            if escaped_abs and abs_escape.exists():
                abs_escape.unlink()

    else:
        print(f"Unknown mode: {m}", file=sys.stderr)
        return 2

    print(f"[verify_integration] PASS mode={m}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
