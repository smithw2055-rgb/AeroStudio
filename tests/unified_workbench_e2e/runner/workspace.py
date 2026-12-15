from __future__ import annotations

import hashlib
import json
import os
import shutil
import stat
import subprocess
import tempfile
from pathlib import Path
from typing import Any

from schema import resolve_fixture_or_repo_path

DEFAULT_WATCHED_REPO_PATHS = [
    "tests/fixtures/inspector_session",
    "src",
    "include",
    "ui",
    "packages",
    "apps",
    "CMakeLists.txt",
]


def _on_rm_error(func: Any, path: str, _exc_info: Any) -> None:
    try:
        os.chmod(path, stat.S_IWRITE)
        func(path)
    except Exception:
        pass


def _make_tree_writable(root: Path) -> None:
    for dirpath, _dirnames, filenames in os.walk(root):
        try:
            os.chmod(dirpath, stat.S_IWRITE | stat.S_IREAD | stat.S_IEXEC)
        except OSError:
            pass
        for fname in filenames:
            fp = Path(dirpath) / fname
            try:
                os.chmod(fp, stat.S_IWRITE | stat.S_IREAD)
            except OSError:
                pass


def _hash_path_state(target: Path) -> dict[str, str]:
    result: dict[str, str] = {}
    if not target.exists():
        return {"<missing>": ""}
    if target.is_file():
        h = hashlib.sha256(target.read_bytes()).hexdigest()
        return {target.as_posix(): h}
    for p in sorted(target.rglob("*")):
        if p.is_file():
            rel = p.relative_to(target).as_posix()
            result[rel] = hashlib.sha256(p.read_bytes()).hexdigest()
    return result


class IsolatedWorkspace:
    def __init__(
        self,
        run_id: str,
        test_id: str,
        studio_root: Path,
        e2e_root: Path,
        manifest_dir: Path,
        ws_config: dict[str, Any] | None,
    ) -> None:
        safe_id = "".join(ch if (ch.isalnum() or ch in "-_") else "_" for ch in test_id)
        self.base_dir = Path(tempfile.gettempdir()) / "aerostudio_unified_e2e" / run_id / safe_id
        self.ws_dir = self.base_dir / "ws"
        self.scratch_dir = self.base_dir / "scratch"
        self.studio_root = studio_root
        self.e2e_root = e2e_root
        self.manifest_dir = manifest_dir
        self.ws_config = ws_config or {}
        self.repo_snapshots: dict[str, dict[str, str]] = {}
        self.repo_git_snapshots: dict[str, str] = {}

    def _git_status_for_path(self, rel: str) -> str:
        try:
            proc = subprocess.run(
                ["git", "status", "--porcelain", "--", rel],
                cwd=str(self.studio_root),
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=10,
            )
            if proc.returncode == 0:
                return proc.stdout.strip()
        except Exception:
            pass
        return ""

    def setup(self) -> None:
        if self.base_dir.exists():
            shutil.rmtree(self.base_dir, onerror=_on_rm_error)
        self.scratch_dir.mkdir(parents=True, exist_ok=True)

        clone_from = self.ws_config.get("clone_from")
        if clone_from:
            src = resolve_fixture_or_repo_path(clone_from, self.studio_root, self.e2e_root)
            if src is None or not src.is_dir():
                raise FileNotFoundError(f"clone_from directory not found: {clone_from}")
            shutil.copytree(src, self.ws_dir)
            _make_tree_writable(self.ws_dir)
        else:
            self.ws_dir.mkdir(parents=True, exist_ok=True)

        overlay_dir = self.ws_config.get("overlay_dir")
        if overlay_dir:
            ov_src = resolve_fixture_or_repo_path(
                overlay_dir, self.studio_root, self.e2e_root, self.manifest_dir
            )
            if ov_src is None or not ov_src.is_dir():
                raise FileNotFoundError(f"overlay_dir not found: {overlay_dir}")
            shutil.copytree(ov_src, self.ws_dir, dirs_exist_ok=True)
            _make_tree_writable(self.ws_dir)

        extra_files = self.ws_config.get("extra_files") or {}
        for rel_path, content in extra_files.items():
            rel_p = Path(rel_path)
            if (
                rel_p.is_absolute()
                or bool(rel_p.drive)
                or bool(rel_p.anchor)
                or ".." in rel_p.parts
                or not rel_p.parts
            ):
                raise ValueError(f"extra_files path escapes workspace: {rel_path}")
            dest = (self.ws_dir / rel_p).resolve()
            if self.ws_dir.resolve() not in dest.parents and dest != self.ws_dir.resolve():
                raise ValueError(f"extra_files resolved path escapes workspace: {rel_path}")
            dest.parent.mkdir(parents=True, exist_ok=True)
            if isinstance(content, (dict, list)):
                dest.write_text(json.dumps(content, indent=2) + "\n", encoding="utf-8")
            else:
                dest.write_text(str(content), encoding="utf-8")

    def snapshot_repo_paths(self, repo_rel_paths: list[str]) -> None:
        for rel in repo_rel_paths:
            if rel in self.repo_snapshots:
                continue
            target = (self.studio_root / rel).resolve()
            self.repo_snapshots[rel] = _hash_path_state(target)
            self.repo_git_snapshots[rel] = self._git_status_for_path(rel)

    def verify_repo_paths_unmodified(self, repo_rel_paths: list[str]) -> list[str]:
        failures: list[str] = []
        for rel in repo_rel_paths:
            target = (self.studio_root / rel).resolve()
            before = self.repo_snapshots.get(rel)
            after = _hash_path_state(target)
            if before is not None and before != after:
                failures.append(f"Repo path content changed during test: {rel}")
                continue
            before_git = self.repo_git_snapshots.get(rel, "")
            after_git = self._git_status_for_path(rel)
            if after_git != before_git:
                failures.append(
                    f"Repo path git status changed during test ({rel}): '{before_git}' -> '{after_git}'"
                )
        return failures

    def cleanup(self) -> None:
        if self.base_dir.exists():
            shutil.rmtree(self.base_dir, onerror=_on_rm_error)
        run_dir = self.base_dir.parent
        try:
            if run_dir.exists() and run_dir.is_dir() and not any(run_dir.iterdir()):
                run_dir.rmdir()
        except OSError:
            pass
