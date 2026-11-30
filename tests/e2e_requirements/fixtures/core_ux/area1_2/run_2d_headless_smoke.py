import os
import shutil
import subprocess
import sys
from pathlib import Path


def main() -> int:
    build_dir = Path(os.environ["AERO_BUILD_DIR"])
    fixtures_dir = Path(os.environ["AERO_FIXTURES_DIR"])
    ws_dir = Path(os.environ["AERO_WORKSPACE"])

    exe = build_dir / "aero_studio.exe"
    if not exe.is_file():
        print(f"[FAIL] Missing executable: {exe}", file=sys.stderr)
        return 1

    src_2d = fixtures_dir / "minimal_2d_project"
    dst_2d = ws_dir.parent / "proj_2d_smoke"
    if dst_2d.exists():
        shutil.rmtree(dst_2d)
    shutil.copytree(src_2d, dst_2d)

    res = subprocess.run(
        [str(exe), "--headless-smoke", "--project", str(dst_2d), "--lang", "en", "--rhi-backend", "sw"],
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=30,
    )
    print(res.stdout, end="")
    if res.stderr:
        print(res.stderr, end="", file=sys.stderr)
    if res.returncode != 0:
        return res.returncode

    expected_tokens = ["Headless smoke OK", "lang=en", "rhi=Software", "entities=2"]
    for tok in expected_tokens:
        if tok not in res.stdout:
            print(f"[FAIL] Missing expected stdout token '{tok}'", file=sys.stderr)
            return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
