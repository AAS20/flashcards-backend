"""Exercise CLI parsing, argv forwarding, and build-directory safety."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DevelopmentCli(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="flashcards-cli-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name) / "source with spaces"
        (self.root / "tools").mkdir(parents=True)
        shutil.copy2(ROOT / "dev", self.root / "dev")
        for script in ("development.py", "dev_quality.py", "vertical_format.py"):
            shutil.copy2(ROOT / "tools" / script, self.root / "tools" / script)
        self.calls = self.root / "calls.json"
        self.fake = self.root / "fake cmake"
        self.fake.write_text(
            "#!/usr/bin/env python3\n"
            "import json, os, sys\n"
            "with open(os.environ['FLASHCARDS_CLI_CALLS'], 'w') as calls:\n"
            "    json.dump(sys.argv[1:], calls)\n"
            "raise SystemExit(int(os.environ.get('FLASHCARDS_CLI_EXIT', 0)))\n"
        )
        self.fake.chmod(0o755)
        self.environment = dict(os.environ, CMAKE=str(self.fake), FLASHCARDS_CLI_CALLS=str(self.calls))

    def invoke(self, *arguments):
        return subprocess.run([self.root / "dev", *arguments], cwd=self.root,
                              env=self.environment, capture_output=True, text=True)

    def test_parameter_remains_one_argument(self):
        argument = "-DMESSAGE=a b; $(printf bad)"
        result = self.invoke("--preset", "release", "configure", argument)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(self.calls.read_text()), [
            "--preset", "release", "-B", str(self.root / "build/release"), argument,
        ])

    def test_child_exit_status(self):
        self.environment["FLASHCARDS_CLI_EXIT"] = "23"
        result = self.invoke("configure")
        self.assertEqual(result.returncode, 23)

    def test_clean_preserves_database_in_unconfigured_directory(self):
        build = self.root / "build/debug"
        build.mkdir(parents=True)
        database = build / "flashcards.db"
        database.write_bytes(b"saved-data")
        self.assertEqual(self.invoke("clean").returncode, 0)
        self.assertEqual(database.read_bytes(), b"saved-data")
        self.assertFalse(self.calls.exists())

    def test_clean_rejects_symlinked_build_directory(self):
        target = self.root / "foreign build"
        target.mkdir()
        build = self.root / "build"
        build.mkdir()
        (build / "debug").symlink_to(target, target_is_directory=True)
        self.assertNotEqual(self.invoke("clean").returncode, 0)
        self.assertFalse(self.calls.exists())

    def test_dry_run_preserves_target_as_single_argument(self):
        result = self.invoke("build", "--dry-run", "--target", "target with spaces")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("'target with spaces'", result.stdout)
        self.assertFalse(self.calls.exists())

    def test_parser_rejects_unknown_preset_and_zero_jobs(self):
        self.assertEqual(self.invoke("build", "--preset", "../tmp").returncode, 2)
        self.assertEqual(self.invoke("build", "--jobs", "0").returncode, 2)


if __name__ == "__main__":
    unittest.main()
