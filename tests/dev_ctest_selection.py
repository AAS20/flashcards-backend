"""Prove targeted native CTest preparation and failure reports in a real tiny build."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
CMAKELISTS = """
cmake_minimum_required(VERSION 4.4.2)
set(CMAKE_TEST_BUILD_DEPENDS ON)
project(LocalCTestFixture LANGUAGES CXX)
enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
foreach(name IN ITEMS selected unrelated)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${name}.stamp"
        COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/${name}.stamp")
    add_custom_target(${name}-artifact DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${name}.stamp")
endforeach()
add_test(NAME fixture-setup COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/setup.done"
    BUILD_DEPENDS selected-artifact)
add_test(NAME fixture-cleanup COMMAND "${CMAKE_COMMAND}" -E touch "${CMAKE_CURRENT_BINARY_DIR}/cleanup.done"
    BUILD_DEPENDS selected-artifact)
add_test(NAME selected COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/check.py"
    "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}"
    BUILD_DEPENDS selected-artifact)
set_tests_properties(fixture-setup PROPERTIES FIXTURES_SETUP runcase LABELS fixture)
set_tests_properties(fixture-cleanup PROPERTIES FIXTURES_CLEANUP runcase LABELS fixture)
set_tests_properties(selected PROPERTIES FIXTURES_REQUIRED runcase LABELS selected)
add_test(NAME unrelated COMMAND "${CMAKE_COMMAND}" -E true BUILD_DEPENDS unrelated-artifact)
"""


class CheckTestSelection(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="flashcards-ctest-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name) / "fixture with spaces"
        self.root.mkdir()
        self.build = self.root / "build" / "debug"
        self.testing = self.build / "Testing"
        self.environment = {key: value for key, value in os.environ.items()
                            if key not in {"CXX", "CC", "CMAKE", "CTEST", "NINJA", "FLASHCARDS_CACHE_SLOT"}}
        cmake = os.environ.get("FLASHCARDS_TEST_CMAKE")
        if cmake:
            self.environment["CMAKE"] = cmake
            self.environment["CTEST"] = str(Path(cmake).with_name("ctest"))
        shutil.copy2(ROOT / "dev", self.root / "dev")
        (self.root / "tools").mkdir()
        for source in ("development.py", "toolchain_state.py", "dev_quality.py", "vertical_format.py", "acceptance.py"):
            shutil.copy2(ROOT / "tools" / source, self.root / "tools" / source)
        (self.root / "CMakeLists.txt").write_text(CMAKELISTS)
        (self.root / "check.py").write_text(
            "from pathlib import Path\n"
            "import sys\n"
            "b, source = map(Path, sys.argv[1:])\n"
            "assert (b / 'selected.stamp').is_file(), 'missing build dependency'\n"
            "assert (b / 'setup.done').is_file(), 'missing fixture setup'\n"
            "assert (source / 'allow').is_file(), 'intentional failure'\n"
        )
        self.run_local(cmake or "cmake", "-S", self.root, "-B", self.build, "-G", "Ninja", expect=0)

    def run_local(self, *args, expect=None):
        completed = subprocess.run(args, cwd=self.root, env=self.environment, capture_output=True, text=True)
        if expect is not None:
            self.assertEqual(completed.returncode, expect, completed.stdout + completed.stderr)
        return completed

    def junit_names(self, tag):
        return {case.get("name") for case in ElementTree.parse(self.testing / f"{tag}results.xml").iter("testcase")}

    def inventory(self, tag):
        table = json.loads((self.testing / f"{tag}inventory.json").read_text())
        return {test["name"] for test in table["tests"]}

    def test_selected_prepares_only_native_dependencies_including_fixtures(self):
        (self.root / "allow").touch()
        selection = ("--name", "^selected$")
        report = self.run_local("./dev", "--verbose", "test", "--list", *selection, expect=0)
        self.assertIn('"name" : "selected"', report.stdout)
        self.assertFalse((self.build / "selected.stamp").exists())
        self.run_local("./dev", "test", "--prepare-only", *selection, expect=0)
        self.assertTrue((self.build / "selected.stamp").is_file())
        self.assertFalse((self.build / "setup.done").exists())
        self.assertFalse((self.build / "unrelated.stamp").exists())
        self.run_local("./dev", "--verbose", "test", *selection, expect=0)
        names = {"selected", "fixture-setup", "fixture-cleanup"}
        self.assertEqual(self.junit_names("selected-"), names)
        self.assertEqual(self.inventory("selected-"), names)
        self.assertTrue((self.build / "cleanup.done").is_file())
        self.assertFalse((self.build / "unrelated.stamp").exists())
        self.assertNotEqual(self.run_local("./dev", "test", "--name", "^absent$").returncode, 0)
        self.run_local("./dev", "test", "--full", expect=0)
        self.assertEqual(self.junit_names(""), names | {"unrelated"})
        self.assertTrue((self.build / "unrelated.stamp").is_file())

    def test_default_test_runs_when_out_of_date_filter_is_not_supported(self):
        ctest = self.environment.get("CTEST", "ctest")
        if "--out-of-date" in self.run_local(ctest, "--help", expect=0).stdout:
            self.skipTest("Fallback applies to CTest without --out-of-date.")
        (self.root / "allow").touch()
        self.run_local("./dev", "test", "--verbose", expect=0)
        names = {"selected", "fixture-setup", "fixture-cleanup", "unrelated"}
        self.assertEqual(self.junit_names("incremental-"), names)
        self.assertTrue((self.build / "unrelated.stamp").is_file())

    def test_failed_and_resume_preserve_reports_and_fixture_dependencies(self):
        selected = self.run_local("./dev", "test", "--name", "^selected$")
        self.assertNotEqual(selected.returncode, 0)
        self.assertIn("intentional failure", selected.stdout)
        old = (self.testing / "selected-results.xml").read_bytes()
        (self.root / "allow").touch()
        self.assertTrue((self.build / "cleanup.done").is_file())
        self.run_local("./dev", "test", "--failed", expect=0)
        self.assertEqual(self.junit_names("failed-"), {"selected", "fixture-setup", "fixture-cleanup"})
        self.assertEqual((self.testing / "selected-results.xml").read_bytes(), old)
        checked = self.run_local("./dev", "--verbose", "test", "--name", "^selected$", "--resume", expect=0)
        self.assertIn(" -F ", checked.stdout)
        self.assertEqual(self.junit_names("resume-"), {"selected", "fixture-setup", "fixture-cleanup"})
        self.assertEqual((self.testing / "selected-results.xml").read_bytes(), old)
        self.assertFalse((self.build / "unrelated.stamp").exists())


if __name__ == "__main__":
    unittest.main()
