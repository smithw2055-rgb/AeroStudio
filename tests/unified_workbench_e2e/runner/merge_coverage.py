"""Combine an inventory with serial live runs and targeted retests, in supplied order."""

from __future__ import annotations

import argparse
from collections import Counter
import json
import os
from pathlib import Path
from tempfile import NamedTemporaryFile
from typing import Any


def read_report(path: Path) -> dict[str, Any]:
    report = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(report.get("tests"), list):
        raise ValueError(f"No test records in {path}")
    return report


def merge(inventory: dict[str, Any], runs: list[dict[str, Any]]) -> dict[str, Any]:
    if inventory.get("mode") == "live" or inventory.get("complete") is False:
        raise ValueError("Inventory must be a finished format-only run")
    items = {}
    for case in inventory["tests"]:
        identifier = case["id"]
        if identifier in items:
            raise ValueError(f"Duplicate inventory ID: {identifier}")
        items[identifier] = {
            "id": identifier,
            "title": case["title"],
            "manifest": case["manifest"],
            "tier": case["tier"],
            "feature": case["feature"],
            "status": "format-only",
            "attempts": [],
        }

    for run in runs:
        if run.get("mode") != "live":
            raise ValueError(f"Non-live report supplied as runtime evidence: {run.get('run_id')}")
        seen = set()
        for case in run["tests"]:
            identifier, status = case["id"], case["status"]
            if identifier in seen or identifier not in items:
                raise ValueError(f"Duplicate or unknown runtime test ID: {identifier}")
            seen.add(identifier)
            item = items[identifier]
            if case["manifest"] != item["manifest"]:
                raise ValueError(f"Manifest changed identity for {identifier}")
            if status == "pending":
                continue
            if status not in {"passed", "failed", "blocked"}:
                raise ValueError(f"Unexpected runtime status for {identifier}: {status}")
            errors = case.get("errors", [])
            # A concurrent authoring edit invalidates the attempt without red-labeling
            # an otherwise passing result. Genuine failures in the same attempt win.
            if status == "failed" and errors and all(
                e.startswith(("Repo path content changed during test: ", "Repo path git status changed during test ("))
                for e in errors
            ):
                status = "blocked"
            item["attempts"].append({
                "run_id": run.get("run_id"),
                "status": status,
                "reported_status": case["status"],
                "seconds": case.get("duration_sec"),
                "errors": errors,
                "steps": case.get("steps", []),
            })
            item["status"] = status

    statuses = Counter(item["status"] for item in items.values())
    return {
        "schema_version": 1,
        "summary": {
            "total": len(items),
            **{key.replace("-", "_"): statuses[key] for key in ("passed", "failed", "blocked", "format-only")},
        },
        "tests": list(items.values()),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inventory", required=True, type=Path)
    parser.add_argument("--report", action="append", type=Path, default=[], help="Live report, oldest first. Repeat for retests.")
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    try:
        result = merge(read_report(args.inventory), [read_report(path) for path in args.report])
    except (OSError, KeyError, ValueError) as exc:
        parser.exit(2, f"{exc}\n")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with NamedTemporaryFile("w", encoding="utf-8", dir=args.out.parent, delete=False) as temp:
        json.dump(result, temp, indent=2)
        temp.write("\n")
        path = Path(temp.name)
    os.replace(path, args.out)
    print(json.dumps(result["summary"]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
