import os
import re
import sys
from pathlib import Path


def strip_comments_and_strings(src: str) -> str:
    # Remove block comments, line comments, and string literals
    pattern = re.compile(
        r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
        re.DOTALL,
    )
    return pattern.sub(" ", src)


def main() -> int:
    studio_root = Path(os.environ.get("AERO_STUDIO_ROOT", r"c:\Projects\AeroStudio"))

    scan_roots = [
        studio_root / "include" / "aero_engine",
        studio_root / "src" / "engine",
    ]
    forbidden_hits: list[str] = []
    scanned_count = 0

    for root in scan_roots:
        if not root.is_dir():
            print(f"[FAIL] Missing engine directory: {root}", file=sys.stderr)
            return 1
        for fpath in sorted(root.rglob("*")):
            if not fpath.is_file() or fpath.suffix.lower() not in {".h", ".hpp", ".c", ".cpp"}:
                continue
            scanned_count += 1
            text = fpath.read_text(encoding="utf-8", errors="replace")
            code_only = strip_comments_and_strings(text)
            for m in re.finditer(r"\b(dynamic_cast|typeid)\b", code_only):
                rel = fpath.relative_to(studio_root).as_posix()
                forbidden_hits.append(f"{rel}: found forbidden RTTI construct '{m.group(1)}'")

    if forbidden_hits:
        for h in forbidden_hits:
            print(f"[FAIL] {h}", file=sys.stderr)
        return 1

    cmake_txt = (studio_root / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
    if "aerostudio_apply_no_rtti(aero_engine)" not in cmake_txt or "/GR-" not in cmake_txt:
        print("[FAIL] CMakeLists.txt missing aerostudio_apply_no_rtti(aero_engine) / /GR-", file=sys.stderr)
        return 1

    probe_txt = (studio_root / "tests" / "e2e_requirements" / "cpp_driver" / "aero_engine_rtti_probe.cpp").read_text(
        encoding="utf-8", errors="replace"
    )
    if "_CPPRTTI" not in probe_txt:
        print("[FAIL] aero_engine_rtti_probe.cpp missing _CPPRTTI compile-time guard", file=sys.stderr)
        return 1

    print(f"[PASS] Zero-RTTI check passed across {scanned_count} aero_engine files")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
