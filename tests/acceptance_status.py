"""Acceptance orchestration must not hide a failed check or an absent schema validator."""
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import acceptance as module
from development import DevError


class AcceptanceStatus(unittest.TestCase):
    def runner(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        opts = SimpleNamespace(allow_partial=True, quick=False, dry_run=False, schema_python=None)
        r = module.Acceptance(SimpleNamespace(options=opts, check_directory=lambda: None, directory=root))
        return root, r

    def execute(self, stages, *, quick=False, allow=True):
        root, r = self.runner()
        r.options.quick = quick
        r.options.allow_partial = allow
        r.stages = lambda: stages
        with patch.object(module, "ROOT", root), patch.object(module, "source_identity", return_value={"head": "fixture"}), redirect_stdout(io.StringIO()):
            try:
                r.run()
                failed = False
            except DevError:
                failed = True
        report = json.loads((r.evidence / "report.json").read_text())
        self.assertEqual(report["source"], {"head": "fixture"})
        return failed, report

    def test_partial_option_never_masks_real_failures(self):
        def fail():
            raise subprocess.CalledProcessError(13, ["fixture"])
        failed, report = self.execute([module.Stage("first", fail), module.Stage("next", lambda: self.fail(), ("first",))])
        self.assertTrue(failed)
        self.assertEqual(report["status"], "FAIL")
        self.assertEqual([(r["status"],r.get("exit_code")) for r in report["stages"]], [("FAIL",13),("SKIP",None)])

    def test_missing_prerequisite_can_only_produce_partial(self):
        def unavailable():
            raise module.Blocked("missing prerequisite")
        for allow in (True, False):
            failed, report = self.execute([module.Stage("external", unavailable)], allow=allow)
            self.assertEqual(failed, not allow)
            self.assertEqual(report["status"], "PARTIAL")
            self.assertEqual(report["stages"][0]["status"], "BLOCKED")

    def test_quick_never_reports_full_acceptance(self):
        for quick, status in ((True, "PARTIAL"), (False, "PASS")):
            failed, report = self.execute([module.Stage("one", lambda: None)], quick=quick)
            self.assertFalse(failed)
            self.assertEqual(report["status"], status)

    def test_reuses_fresh_release_consumer_evidence(self):
        root, r = self.runner()
        r.evidence = root
        folder = root / "Testing"
        folder.mkdir()
        inventory = {"tests": [
            {"name": "consumer-source", "properties": [{"name": "LABELS", "value": ["external-consumer"]}]},
            {"name": "pure-unit", "properties": [{"name": "LABELS", "value": ["unit"]}]},
        ]}

        def write_results(*args):
            (folder / "inventory.json").write_text(json.dumps(inventory))
            (folder / "results.xml").write_text(
                '<testsuite><testcase name="consumer-source" status="run"/>'
                '<testcase name="pure-unit" status="run"/></testsuite>'
            )

        with patch.object(r, "dev", side_effect=write_results) as dev:
            r.release()
            r.independent_consumers()
            dev.assert_called_once_with("test", "--full")
        self.assertEqual(json.loads((root / "independent-consumers.json").read_text()), {
            "source": "release-results.xml", "passed": ["consumer-source"],
        })
        with patch.object(r, "dev"):
            with self.assertRaisesRegex(DevError, "fresh .*inventory"):
                r.release()

    def test_missing_skipped_failed_or_duplicated_consumer_is_not_a_pass(self):
        root, r = self.runner()
        r.evidence = root
        (root / "release-inventory.json").write_text(json.dumps({"tests": [
            {"name": "consumer", "properties": [{"name": "LABELS", "value": ["external-consumer"]}]},
        ]}))
        output = root / "release-results.xml"
        passed = '<testcase name="consumer" status="run"/>'
        for cases in ([], [passed, passed], ['<testcase name="consumer" status="notrun"><skipped/></testcase>'],
                      ['<testcase name="consumer" status="run"><failure/></testcase>']):
            with self.subTest(cases=cases):
                output.write_text("<testsuite>" + "".join(cases) + "</testsuite>")
                with self.assertRaises(DevError):
                    r.independent_consumers()
                self.assertFalse((root / "independent-consumers.json").exists())

    def test_absent_modules_do_not_count_as_schema_pass(self):
        _, r = self.runner()
        with patch.object(r, "command", side_effect=subprocess.CalledProcessError(1, ["python"])):
            with self.assertRaisesRegex(module.Blocked, "jsonschema"):
                r.official_schema()

    def test_validator_failure_is_not_an_environment_skip(self):
        root, r = self.runner()
        r.evidence = root
        with patch.object(r, "command", side_effect=["", subprocess.CalledProcessError(1, ["validator"])]):
            with self.assertRaises(subprocess.CalledProcessError):
                r.official_schema(root / "corpus")
        self.assertFalse((root / "openapi-live.txt").exists())


if __name__ == "__main__":
    unittest.main()
