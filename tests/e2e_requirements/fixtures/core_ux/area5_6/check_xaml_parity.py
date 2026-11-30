import os
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

XAML_KEY = "{http://schemas.microsoft.com/winfx/2006/xaml}Key"
EXPECTED_FLOW = {
    "en": "LeftToRight",
    "zh": "LeftToRight",
    "jp": "LeftToRight",
    "ar": "RightToLeft",
}


def main() -> int:
    studio_root = Path(os.environ.get("AERO_STUDIO_ROOT", ".")).resolve()
    ui_dir = studio_root / "ui"
    dicts: dict[str, dict[str, str]] = {}

    for lang, expected_flow in EXPECTED_FLOW.items():
        path = ui_dir / f"Language-{lang}.xaml"
        if not path.is_file():
            print(f"[FAIL] Missing localization dictionary: {path}", file=sys.stderr)
            return 1
        raw = path.read_text(encoding="utf-8")
        root = ET.fromstring(raw)
        entries: dict[str, str] = {}
        for child in root:
            key = child.attrib.get(XAML_KEY)
            if not key:
                print(f"[FAIL] {path.name}: element <{child.tag}> missing x:Key", file=sys.stderr)
                return 1
            if key in entries:
                print(f"[FAIL] {path.name}: duplicate x:Key '{key}'", file=sys.stderr)
                return 1
            val = (child.text or "").strip()
            if not val:
                print(f"[FAIL] {path.name}: empty value for x:Key '{key}'", file=sys.stderr)
                return 1
            entries[key] = val

        if entries.get("Flow") != expected_flow:
            print(
                f"[FAIL] {path.name}: Flow='{entries.get('Flow')}', expected '{expected_flow}'",
                file=sys.stderr,
            )
            return 1
        dicts[lang] = entries

    base_keys = set(dicts["en"].keys())
    for lang in ("zh", "jp", "ar"):
        cur_keys = set(dicts[lang].keys())
        missing = sorted(base_keys - cur_keys)
        extra = sorted(cur_keys - base_keys)
        if missing or extra:
            print(
                f"[FAIL] Key mismatch in Language-{lang}.xaml: missing={missing[:10]}, extra={extra[:10]}",
                file=sys.stderr,
            )
            return 1

    print(f"[PASS] 4-language XAML parity verified ({len(base_keys)} keys each, RTL verified for ar)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
