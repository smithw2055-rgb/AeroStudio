import unittest

from merge_coverage import merge


def case(identifier, status, errors=None):
    return {"id": identifier, "title": identifier, "manifest": f"specs/{identifier}.e2e.json",
            "tier": 1, "feature": "F", "status": status, "errors": errors or []}


def live(run_id, *tests):
    return {"mode": "live", "run_id": run_id, "tests": list(tests)}


class MatrixCoverageTests(unittest.TestCase):
    def setUp(self):
        self.inventory = {"mode": "validate_and_dry_run", "complete": True, "tests": [
            case(identifier, "format-only") for identifier in ("ok", "failure", "missing", "pending", "unstable")
        ]}

    def test_runtime_attempts_never_inflate_format_only_results(self):
        result = merge(self.inventory, [live("initial", case("ok", "passed"), case("failure", "failed", ["bad value"]),
                                             case("missing", "blocked"), case("pending", "pending"),
                                             case("unstable", "failed", ["Repo path content changed during test: ui"]))])
        self.assertEqual(result["summary"], {"total": 5, "passed": 1, "failed": 1, "blocked": 2, "format_only": 1})

    def test_pending_retest_does_not_overwrite_older_attempt(self):
        initial = live("initial", case("failure", "failed"), case("ok", "passed"))
        retry = live("retry", case("failure", "passed"), case("ok", "pending"))
        result = merge(self.inventory, [initial, retry])
        items = {item["id"]: item for item in result["tests"]}
        self.assertEqual([attempt["status"] for attempt in items["failure"]["attempts"]], ["failed", "passed"])
        self.assertEqual(items["ok"]["status"], "passed")
        self.assertEqual(len(items["ok"]["attempts"]), 1)

    def test_repository_conflict_does_not_hide_assertion_failure(self):
        run = live("initial", case("failure", "failed", ["bad value", "Repo path content changed during test: ui"]))
        self.assertEqual(merge(self.inventory, [run])["summary"]["failed"], 1)

    def test_reject_nonlive_reports(self):
        with self.assertRaisesRegex(ValueError, "Non-live"):
            merge(self.inventory, [self.inventory])

    def test_reject_unknown_or_duplicate_ids(self):
        with self.assertRaisesRegex(ValueError, "unknown"):
            merge(self.inventory, [live("initial", case("wrong", "passed"))])
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            merge(self.inventory, [live("initial", case("ok", "passed"), case("ok", "failed"))])


if __name__ == "__main__":
    unittest.main()
