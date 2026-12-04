"""Exercise CLI parsing, argv forwarding, and build-directory safety."""
import fcntl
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
        for script in ("development.py", "dev_quality.py", "vertical_format.py", "acceptance.py", "toolchain_state.py"):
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
        self.environment.pop("FLASHCARDS_CACHE_SLOT", None)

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

    def test_named_cache_slot_reuses_separate_preset_path(self):
        self.environment["FLASHCARDS_CACHE_SLOT"] = "gcc16-cmake442"
        for _ in range(2):
            result = self.invoke("--preset", "release", "configure")
            self.assertEqual(result.returncode, 0, result.stderr)
            argv = json.loads(self.calls.read_text())
            self.assertEqual(argv[argv.index("-B") + 1], str(self.root / "build/cache/gcc16-cmake442/release"))
        self.environment["FLASHCARDS_CACHE_SLOT"] = "../foreign"
        self.calls.unlink()
        rejected = self.invoke("configure")
        self.assertNotEqual(rejected.returncode, 0)
        self.assertIn("FLASHCARDS_CACHE_SLOT", rejected.stderr)
        self.assertFalse(self.calls.exists())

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

    def test_acceptance_dry_run_does_not_create_evidence_or_call_tools(self):
        result = self.invoke("acceptance", "--dry-run")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("workflow-sender", result.stdout)
        self.assertIn("differential", result.stdout)
        self.assertFalse((self.root / "build").exists())
        self.assertFalse(self.calls.exists())

    def test_docker_can_export_and_reuse_a_local_buildkit_cache(self):
        self.environment["DOCKER"] = str(self.fake)
        cache = self.root / "build" / "layer cache"
        cold = self.invoke("docker", "build", "--cache-dir", str(cache), "--dry-run")
        self.assertEqual(cold.returncode, 0, cold.stderr)
        self.assertIn("buildx build --load", cold.stdout)
        self.assertIn(f"type=local,dest={cache},mode=max", cold.stdout)
        self.assertNotIn("--cache-from", cold.stdout)
        cache.mkdir(parents=True)
        (cache / "index.json").write_text("{}")
        warm = self.invoke("docker", "test", "--cache-dir", str(cache), "--dry-run")
        self.assertEqual(warm.returncode, 0, warm.stderr)
        self.assertIn(f"type=local,src={cache}", warm.stdout)
        self.assertIn("--target checks", warm.stdout)
        self.assertNotIn("--load", warm.stdout)
        invalid = self.invoke("docker", "build", "--cache-dir", "recursive-cache", "--dry-run")
        self.assertNotEqual(invalid.returncode, 0)

    def test_workflow_dry_run_does_not_create_output(self):
        target = self.root / "should not exist.dot"
        result = self.invoke("workflow", "graph", "deck-details", "--output", str(target), "--dry-run")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("flashcards-workflow-inspect", result.stdout)
        self.assertFalse(target.exists())
        self.assertFalse(self.calls.exists())

    def test_workflow_atomic_output_and_refusal_to_overwrite(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        from dev_quality import DevError, write_graph

        path = self.root / "graph with spaces.dot"
        write_graph(path, "digraph workflow {}\n")
        self.assertEqual(path.read_text(), "digraph workflow {}\n")
        with self.assertRaisesRegex(DevError, "already exists"):
            write_graph(path, "different")
        self.assertEqual(path.read_text(), "digraph workflow {}\n")
        target = self.root / "dangling.dot"
        target.symlink_to(self.root / "missing")
        with self.assertRaisesRegex(DevError, "symbolic link"):
            write_graph(target, "different")
        self.assertFalse((self.root / "missing").exists())
        self.assertEqual(list(self.root.glob(".workflow-graph-*")), [])

    def test_same_path_compiler_with_same_stat_is_rejected(self):
        compiler = self.root / "compiler"
        compiler.write_text(
            "#!/bin/sh\n"
            'case "$1" in\n'
            " --version) echo 'GCC 16.2.1';;\n"
            " -print-file-name=libstdc++.so) echo 'libstdc++.so';;\n"
            " -dumpmachine) echo 'test-linux-gnu';;\n"
            "esac\n"
            "# A\n"
        )
        compiler.chmod(0o755)
        for key in ("CXX", "CC", "CTEST", "NINJA"):
            self.environment.pop(key, None)
        for key in ("CMAKE", "CTEST"):
            fake = self.root / f"{key.lower()} adapter"
            fake.write_text(
                "#!/usr/bin/env python3\n"
                "import os, sys\n"
                "if sys.argv[1:] == ['--version']:\n"
                "    print('tool version 4.5.1')\n"
                "else:\n"
                "    open(os.environ['FLASHCARDS_CLI_CALLS'], 'w').write('started')\n"
            )
            fake.chmod(0o755)
            self.environment[key] = str(fake)
        build = self.root / "build/debug"
        build.mkdir(parents=True)
        (build / "CMakeCache.txt").write_text(
            f"CMAKE_HOME_DIRECTORY:INTERNAL={self.root}\n"
            f"CMAKE_CACHEFILE_DIR:INTERNAL={build}\n"
            "CMAKE_GENERATOR:INTERNAL=Ninja\n"
            f"CMAKE_CXX_COMPILER:FILEPATH={compiler}\n"
        )
        first = self.invoke("build")
        self.assertEqual(first.returncode, 0, first.stderr)
        self.assertTrue(self.calls.exists())
        self.calls.unlink()
        fingerprint = build / "toolchain-fingerprint.json"
        # Start from the old stamp structure and confirm it is upgraded.
        legacy = json.loads(fingerprint.read_text())
        legacy["compiler"].pop("sha256")
        fingerprint.write_text(json.dumps(legacy))
        adopted = self.invoke("build")
        self.assertEqual(adopted.returncode, 0, adopted.stderr)
        self.calls.unlink()
        previous = fingerprint.read_bytes()
        self.assertIn(b'"sha256"', previous)

        seen = compiler.stat()
        compiler.write_text(compiler.read_text().replace("# A", "# B"))
        os.utime(compiler, ns=(seen.st_atime_ns, seen.st_mtime_ns))
        self.assertEqual(compiler.stat().st_size, seen.st_size)
        self.assertEqual(compiler.stat().st_mtime_ns, seen.st_mtime_ns)

        for command in ("build", "test"):
            rejected = self.invoke(command)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn("toolchain changed", rejected.stderr)
            self.assertFalse(self.calls.exists())
            self.assertEqual(fingerprint.read_bytes(), previous)

    def test_build_lock_never_interrupts_the_current_owner(self):
        directory = self.root / "build" / "release"
        directory.mkdir(parents=True)
        with (directory / ".flashcards.lock").open("a+b") as owner:
            fcntl.flock(owner, fcntl.LOCK_EX | fcntl.LOCK_NB)
            result = self.invoke("configure", "--preset", "release")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("Another command", result.stderr)
        self.assertFalse(self.calls.exists())


if __name__ == "__main__":
    unittest.main()
