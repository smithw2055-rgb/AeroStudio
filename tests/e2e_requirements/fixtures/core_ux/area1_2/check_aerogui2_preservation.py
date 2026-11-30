import argparse
import os
import subprocess
import sys
from pathlib import Path

PROTECTED_CHECKS = [
    ("include/aero/visual/VisualTree.hpp", (), ("hitTestBorderOnly", "SetHitTestBorderOnly")),
    ("src/visual/VisualHostBindings.cpp", (), ("Visual_SetHitTestBorderOnly",)),
    ("src/visual/VisualInputRouter.cpp", (), ("hitTestBorderOnly",)),
    ("src/visual/VisualTree.cpp", (), ("VisualWorld::SetHitTestBorderOnly",)),
    ("stdlib/Aero.Native/NativeVisual.rs", (), ("Visual_SetHitTestBorderOnly",)),
    ("stdlib/Aero.UI.Controls/ButtonsAndRanges.rs", ("stdlib/Aero.UI/ButtonsAndRanges.rs",), ("OnMouseLeftButtonDown",)),
    ("stdlib/Aero.UI.Core/UIElement.rs", ("stdlib/Aero.UI.Core/Core.rs", "stdlib/Aero.UI/Core.rs"), ("Visual_SetHitTestBorderOnly",)),
    ("stdlib/Aero.UI.Controls/TextAndEditControls.rs", ("stdlib/Aero.UI/TextAndEditControls.rs",), ("IsMultilineLayout", "SyncTextVisualAlignment")),
    ("tests/microkernel_tests.cpp", (), ("SetHitTestBorderOnly",)),
    ("tests/v3_legacy_samples_tests.cpp", (), ("round4fixes",)),
]


def run_git(repo: Path, args: list[str]) -> str:
    res = subprocess.run(
        ["git", "-C", str(repo), *args],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=30,
    )
    if res.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed ({res.returncode}): {res.stderr}")
    return res.stdout


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--mode", choices=["gate", "zero_reverts"], required=True)
    args = parser.parse_args()

    studio_root = Path(os.environ.get("AERO_STUDIO_ROOT", r"c:\Projects\AeroStudio"))
    aerogui2_root = studio_root.parent / "AeroGUI2"
    if not aerogui2_root.is_dir():
        print(f"[FAIL] AeroGUI2 directory not found: {aerogui2_root}", file=sys.stderr)
        return 1

    resolved_paths: list[str] = []
    for primary, fallbacks, required_symbols in PROTECTED_CHECKS:
        candidates = [primary, *fallbacks]
        fpath: Path | None = None
        rel_used = primary
        for rel in candidates:
            cand = aerogui2_root / rel
            if cand.is_file() and cand.stat().st_size > 0:
                fpath = cand
                rel_used = rel
                break
        if fpath is None:
            print(f"[FAIL] Protected file missing or empty (tried {candidates}) under {aerogui2_root}", file=sys.stderr)
            return 1

        content = fpath.read_text(encoding="utf-8", errors="replace")
        missing = [sym for sym in required_symbols if sym not in content]
        if missing:
            print(f"[FAIL] Protected file {rel_used} missing preserved symbol(s): {missing}", file=sys.stderr)
            return 1
        resolved_paths.append(rel_used)

    if args.mode == "zero_reverts":
        numstat_out = run_git(aerogui2_root, ["diff", "--numstat", "--", *resolved_paths])
        for line in numstat_out.splitlines():
            parts = line.split("\t")
            if len(parts) >= 3:
                added = int(parts[0]) if parts[0].isdigit() else 0
                deleted = int(parts[1]) if parts[1].isdigit() else 0
                path_norm = parts[2].strip().replace("\\", "/")
                if deleted > 0 and added == 0:
                    print(f"[FAIL] Protected file has unstaged deletions without additions: {path_norm} (+{added}/-{deleted})", file=sys.stderr)
                    return 1

    print(f"[PASS] AeroGUI2 10 protected files verified (mode={args.mode}, count={len(resolved_paths)})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
