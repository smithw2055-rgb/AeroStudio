import argparse
import json
import sys
from pathlib import Path


def load_state(path_str: str) -> dict:
    p = Path(path_str)
    if not p.is_file():
        raise FileNotFoundError(f"Missing driver state JSON: {p}")
    return json.loads(p.read_text(encoding="utf-8"))


def check_no_errors(state: dict, keyword: str | None = None) -> None:
    for entry in state.get("console_entries") or []:
        sev = str(entry.get("severity", "")).lower()
        msg = str(entry.get("message", ""))
        if sev in ("error", "fatal"):
            if keyword is None or keyword.lower() in msg.lower():
                raise AssertionError(f"Unexpected console {sev}: {msg}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--state", required=True)
    parser.add_argument("--mode", required=True)
    parser.add_argument("--state2", default="")
    args = parser.parse_args()

    s = load_state(args.state)
    v = s.get("variables") or {}
    m = args.mode

    if m == "dock_v2":
        dock_v2 = str(v.get("dock_v2_spec", ""))
        saved = str(v.get("saved_layout", ""))
        assert dock_v2.startswith("aero-dock-v2:"), f"Expected aero-dock-v2: prefix, got {dock_v2!r}"
        assert "|" not in dock_v2, f"Pure DockingWorkspace.SerializeLayout() must not contain '|': {dock_v2!r}"
        assert saved.startswith("aero-dock-v2:"), f"Expected saved_layout aero-dock-v2:, got {saved!r}"
        assert v.get("center_restored") == "script", f"Expected center_restored=='script', got {v.get('center_restored')!r}"
    elif m == "tearoff_sync":
        buf0 = str(v.get("buf_before", ""))
        buf1 = str(v.get("buf_after", ""))
        assert len(buf0) > 0 and buf0 == buf1, "Script buffer changed or empty across tear-off/redock"
        assert "CrateMover" in buf1, "Expected CrateMover in restored script buffer"
        rgba = v.get("rgba") or {}
        assert int(rgba.get("distinct_colors_sampled", 0)) > 16, f"Unexpectedly low colors: {rgba}"
        check_no_errors(s)
    elif m == "dock_v1_compat":
        assert v.get("v1_ok") is True, f"v1 layout restore returned {v.get('v1_ok')!r}"
        assert v.get("center_after") == "script", f"Expected center=='script', got {v.get('center_after')!r}"
        dock_after = str(v.get("dock_after", ""))
        assert dock_after.startswith("aero-dock-v2:"), f"Expected upgraded aero-dock-v2:, got {dock_after!r}"
        assert "250" in dock_after, f"Expected left ratio 250 preserved in {dock_after!r}"
    elif m == "dock_corrupt_fallback":
        for k in ("bad_v2_ok", "bad_v1_ok", "empty_ok", "unknown_ok"):
            assert v.get(k) is False, f"Expected {k} to be False, got {v.get(k)!r}"
        rgba = v.get("rgba") or {}
        assert int(rgba.get("distinct_colors_sampled", 0)) > 16, f"Workspace failed to render after corrupt specs: {rgba}"
    elif m == "unregister_pane":
        assert v.get("unreg_missing") is False, f"Expected unreg_missing==False, got {v.get('unreg_missing')!r}"
        assert v.get("max_ok") is True, f"Expected max_ok==True, got {v.get('max_ok')!r}"
        assert v.get("is_max_before") is True, f"Expected is_max_before==True, got {v.get('is_max_before')!r}"
        assert v.get("unreg_max_ok") is True, f"Expected unreg_max_ok==True, got {v.get('unreg_max_ok')!r}"
        assert v.get("is_max_after") is False, f"Expected is_max_after==False, got {v.get('is_max_after')!r}"
        rgba = v.get("rgba") or {}
        assert int(rgba.get("distinct_colors_sampled", 0)) > 16, f"Render failed after unregister: {rgba}"
    elif m == "lang_switch_4":
        assert v.get("play_en") == "Play", f"play_en={v.get('play_en')!r}"
        assert v.get("play_zh") and v.get("play_zh") != "Play", f"play_zh={v.get('play_zh')!r}"
        assert v.get("play_jp") and v.get("play_jp") != "Play", f"play_jp={v.get('play_jp')!r}"
        assert v.get("play_ar") == "\u062a\u0634\u063a\u064a\u0644", f"play_ar={v.get('play_ar')!r}"
        assert v.get("flow_en") == "LeftToRight"
        assert v.get("flow_ar") == "RightToLeft"
        h_en = (v.get("en_rgba") or {}).get("fnv1a_hash")
        h_ar = (v.get("ar_rgba") or {}).get("fnv1a_hash")
        assert h_en and h_ar and h_en != h_ar, f"Expected distinct en vs ar RGBA hashes: {h_en} vs {h_ar}"
        assert int((v.get("ar_rgba") or {}).get("distinct_colors_sampled", 0)) > 16
    elif m == "rtl_narrow_bounds":
        assert s.get("flow_direction") == "RightToLeft"
        assert v.get("ar_flow") == "RightToLeft"
        assert s.get("window_width") == 640 and s.get("window_height") == 480
        assert float(v.get("lr_w", -1)) == 640.0 and float(v.get("lr_h", -1)) == 480.0
        assert float(v.get("md_w", -1)) == 640.0
        md_h = float(v.get("md_h", -1))
        assert 0.0 < md_h <= 480.0, f"Invalid MainDock.ActualHeight at 640x480: {md_h}"
        assert int(s.get("viewport_rhi_width", 0)) > 0 and int(s.get("viewport_rhi_height", 0)) > 0
        rgba = v.get("ar_rgba") or {}
        assert int(rgba.get("distinct_colors_sampled", 0)) > 16
        assert int(rgba.get("non_black_pixels_sampled", 0)) > 1000
        check_no_errors(s)
    elif m == "themes_4_distinct":
        keys = ("dark_slate", "midnight", "light", "high_contrast")
        hashes = []
        for k in keys:
            st = v.get(k) or {}
            assert int(st.get("distinct_colors_sampled", 0)) > 16, f"Theme {k} low color count: {st}"
            hashes.append(st.get("fnv1a_hash"))
        assert len(set(hashes)) == 4, f"Expected 4 distinct theme hashes, got {dict(zip(keys, hashes))}"
    elif m == "theme_unchanged":
        h0 = (v.get("before") or {}).get("fnv1a_hash")
        h1 = (v.get("after") or {}).get("fnv1a_hash")
        assert h0 and h0 == h1, f"Theme changed unexpectedly on invalid name: {h0} != {h1}"
    elif m == "dpi_crisp":
        s2 = load_state(args.state2)
        v2 = s2.get("variables") or {}
        assert float(v.get("lr_w", 0)) == 1440.0 and float(v.get("lr_h", 0)) == 860.0
        assert float(v2.get("lr_w", 0)) == 1440.0 and float(v2.get("lr_h", 0)) == 860.0
        assert "DPI: 100%" in str(v.get("status_txt", ""))
        assert "DPI: 200%" in str(v2.get("status_txt", ""))
        rhi_w1 = int(s.get("viewport_rhi_width", 0))
        rhi_h1 = int(s.get("viewport_rhi_height", 0))
        rhi_w2 = int(s2.get("viewport_rhi_width", 0))
        rhi_h2 = int(s2.get("viewport_rhi_height", 0))
        assert rhi_w1 > 0 and rhi_h1 > 0
        assert rhi_w2 >= (rhi_w1 * 2 - 4) and rhi_h2 >= (rhi_h1 * 2 - 4), (
            f"Expected ~2x viewport RHI scaling, got 1x={rhi_w1}x{rhi_h1} vs 2x={rhi_w2}x{rhi_h2}"
        )
        r1 = v.get("rgba_1x") or {}
        r2 = v2.get("rgba_2x") or {}
        r2_log = v2.get("rgba_2x_logical") or {}
        assert int(r1.get("distinct_colors_sampled", 0)) > 16
        assert int(r2.get("distinct_colors_sampled", 0)) > 16
        assert int(r1.get("non_black_pixels_sampled", 0)) > 1000
        assert int(r2.get("non_black_pixels_sampled", 0)) > 1000
        assert int(r2.get("width", 0)) == 2880 and int(r2.get("height", 0)) == 1720
        assert int(r2.get("byte_length", 0)) == 4 * int(r1.get("byte_length", 0))
        assert r1.get("fnv1a_hash") and r2.get("fnv1a_hash") and r1.get("fnv1a_hash") != r2.get("fnv1a_hash")
        assert r2_log.get("fnv1a_hash") and r1.get("fnv1a_hash") != r2_log.get("fnv1a_hash"), (
            "Expected 1x and 2x DPI renders to produce distinct pixel output"
        )
        check_no_errors(s)
        check_no_errors(s2)
    elif m == "inspector_cards_and_mixed":
        before_ents = (v.get("before_reset") or {}).get("entities") or []
        reset_ents = (v.get("after_reset") or {}).get("entities") or []
        paste_ents = (v.get("after_paste") or {}).get("entities") or []
        batch_ents = (v.get("after_batch_edit") or {}).get("entities") or []
        assert len(before_ents) >= 4 and len(reset_ents) >= 4 and len(paste_ents) >= 4 and len(batch_ents) >= 4
        b_pos = before_ents[3].get("pos") or []
        r_pos = reset_ents[3].get("pos") or []
        p_pos = paste_ents[3].get("pos") or []
        assert len(b_pos) == 3 and abs(float(b_pos[1]) - 1.0) < 1e-3, f"before_reset pos={b_pos}"
        assert len(r_pos) == 3 and all(abs(float(x)) < 1e-3 for x in r_pos), f"after_reset not 0,0,0: {r_pos}"
        assert len(p_pos) == 3 and abs(float(p_pos[1]) - 1.0) < 1e-3, f"after_paste pos={p_pos}"
        h_single = (v.get("single_posy_rgba") or {}).get("fnv1a_hash")
        h_mixed = (v.get("mixed_posy_rgba") or {}).get("fnv1a_hash")
        assert h_single and h_mixed and h_single != h_mixed, (
            f"Expected mixed indicator render hash delta vs single entity: {h_single} vs {h_mixed}"
        )
        y3 = float((batch_ents[2].get("pos") or [0, 0, 0])[1])
        y4 = float((batch_ents[3].get("pos") or [0, 0, 0])[1])
        assert abs(y3 - y4) < 1e-3, f"Expected entities 3 and 4 to share batch-edited Y: y3={y3}, y4={y4}"
        assert abs(y3) > 0.1 and abs(y3 - 1.0) > 0.1, f"Expected batch-edited Y to change from 0.0 and 1.0, got {y3}"
        check_no_errors(s)
    elif m == "generalized_tearoff":
        lb = str(v.get("layout_before", ""))
        li = str(v.get("layout_inspector_torn", ""))
        lr = str(v.get("layout_redocked", ""))
        assert "inspector" in lb and "assets" in lb, f"layout_before missing inspector/assets: {lb!r}"
        assert "inspector" in lr and "assets" in lr, f"layout_redocked missing inspector/assets: {lr!r}"
        rb = v.get("rgba_before") or {}
        ri = v.get("rgba_inspector_torn") or {}
        r2 = v.get("rgba_both_torn") or {}
        rr = v.get("rgba_redocked") or {}
        for tag, st in (("before", rb), ("inspector_torn", ri), ("both_torn", r2), ("redocked", rr)):
            assert int(st.get("distinct_colors_sampled", 0)) > 16, f"{tag} low color count: {st}"
        assert rb.get("fnv1a_hash") != ri.get("fnv1a_hash"), "Expected render delta after tearing off inspector"
        assert r2.get("fnv1a_hash") != rr.get("fnv1a_hash"), "Expected render delta after redocking panes"
        assert li != lb or ri.get("fnv1a_hash") != r2.get("fnv1a_hash"), (
            "Expected MainDock layout or render state change across inspector/assets tear-off"
        )
        check_no_errors(s)
    elif m == "rtl_theme_mirror":
        assert s.get("flow_direction") == "RightToLeft"
        h_en_def = (v.get("en_default") or {}).get("fnv1a_hash")
        h_en_light = (v.get("en_light") or {}).get("fnv1a_hash")
        h_ar_light = (v.get("ar_light") or {}).get("fnv1a_hash")
        assert len({h_en_def, h_en_light, h_ar_light}) == 3, "Expected distinct renders across theme + RTL states"
    elif m == "high_contrast_tokens":
        hc = v.get("hc_rgba") or {}
        dk = v.get("dark_rgba") or {}
        assert int(hc.get("distinct_colors_sampled", 0)) > 16
        assert hc.get("fnv1a_hash") != dk.get("fnv1a_hash")
        check_no_errors(s)
    elif m == "presets_v2":
        specs = [str(v.get(k, "")) for k in ("p_default", "p_2d", "p_anim", "p_script", "p_tall")]
        for sp in specs:
            assert sp.startswith("aero-dock-v2:"), f"Preset did not produce aero-dock-v2: spec: {sp!r}"
        assert len(set(specs)) >= 3, f"Expected distinct layouts across named presets, got {specs}"
    elif m == "no_console_errors":
        check_no_errors(s)
    else:
        raise ValueError(f"Unknown mode: {m}")

    print(f"[PASS] check_driver_state mode={m}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
