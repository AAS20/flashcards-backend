"""Build and test operations for the Flashcards development entry point."""
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys

import toolchain_state
from time import perf_counter

ROOT = Path(__file__).resolve().parents[1]
EXECUTION_PRESETS = ("execution", "execution-asan", "execution-ubsan", "execution-tsan")
WORKFLOW_PRESETS = ("workflow-sync", "workflow-execution", "workflow-asan", "workflow-ubsan", "workflow-tsan")
PRESETS = ("debug", "release", "relwithdebinfo", "asan", "ubsan", "tsan", "ci", "ci-unit", *EXECUTION_PRESETS, *WORKFLOW_PRESETS)


class DevError(Exception):
    """A local configuration error that can be corrected by the developer."""


class Build:
    def __init__(self, options):
        self.options = options
        self.preset = getattr(options, "preset", "debug")
        slot = os.environ.get("FLASHCARDS_CACHE_SLOT", "")
        if slot and not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]{0,47}", slot):
            raise DevError("FLASHCARDS_CACHE_SLOT must be a name of 1–48 letters, digits, underscores or hyphens.")
        root = ROOT / "build"
        self.directory = (root / "cache" / slot if slot else root) / self.preset

    @staticmethod
    def tool(name, fallback):
        program = os.environ.get(name, fallback)
        path = shutil.which(program) if program else None
        if not path:
            raise DevError(f"Cannot find {name} executable {program!r}. Set {name} to an executable path.")
        return path

    def run(self, *arguments, capture=False, cwd=ROOT):
        argv = list(map(str, arguments))
        if self.options.dry_run or self.options.verbose:
            print(shlex.join(argv), flush=True)
        if self.options.dry_run:
            return ""
        completed = subprocess.run(argv, cwd=cwd, check=True, text=True, capture_output=capture)
        return completed.stdout if capture else None

    def cmake(self, *arguments, **kwargs):
        return self.run(self.tool("CMAKE", "cmake"), *arguments, **kwargs)

    def ctest(self, *arguments, **kwargs):
        return self.run(self.tool("CTEST", "ctest"), "--test-dir", self.directory, *arguments, **kwargs)

    @property
    def jobs(self):
        return ["--parallel", str(self.options.jobs)] if self.options.jobs else []

    @property
    def cache(self):
        return self.directory / "CMakeCache.txt"

    def read_cache(self):
        if not self.cache.is_file():
            return {}
        entries = {}
        for line in self.cache.read_text().splitlines():
            match = re.fullmatch(r"([^#/:][^:]*):[^=]+=(.*)", line)
            if match:
                entries[match[1]] = match[2]
        return entries

    def record_execution_fingerprint(self):
        cache = self.read_cache()
        if not cache:
            return
        enabled = cache.get("CQRS_ENABLE_EXECUTION") in ("ON", "TRUE", "1")
        if enabled and not cache.get("CQRS_EXECUTION_SELECTED_PROVIDER"):
            raise DevError("The configured execution build has no validated sender provider.")
        metadata = {
            "enabled": enabled,
            "provider": cache.get("CQRS_EXECUTION_SELECTED_PROVIDER") if enabled else None,
            "dependency": cache.get("CQRS_EXECUTION_RESOLVED_INPUT") if enabled else None,
            "compiler": cache.get("CMAKE_CXX_COMPILER"),
            "sanitizer": cache.get("FLASHCARDS_SANITIZER", ""),
        }
        stamp = self.directory / "execution-provider.json"
        value = json.dumps(metadata, indent=2, sort_keys=True) + "\n"
        if not stamp.exists() or stamp.read_text() != value:
            pending = stamp.with_suffix(".tmp")
            pending.write_text(value)
            pending.replace(stamp)
        if enabled:
            print(f"CQRS execution: {metadata['provider']} ({metadata['dependency']})")

    def check_directory(self):
        # Never treat a symlinked build root or foreign cache as a managed build.
        if self.directory.resolve() != self.directory:
            raise DevError(f"Build path traverses a symbolic link: {self.directory}")
        values = self.read_cache()
        if not values:
            if any((self.directory / name).exists() for name in ("build.ninja", "CMakeFiles", "Makefile")):
                raise DevError(f"Found unmanaged build files without a Flashcards cache: {self.directory}")
            return
        actual = Path(values.get("CMAKE_HOME_DIRECTORY", "")).resolve()
        cache_directory = Path(values.get("CMAKE_CACHEFILE_DIR", "")).resolve()
        if actual != ROOT or cache_directory != self.directory or values.get("CMAKE_GENERATOR") != "Ninja":
            raise DevError(f"The CMake cache does not identify this Flashcards build: {self.cache}")

    def configure(self):
        self.check_directory()
        variables = {
            "CXX": ("CMAKE_CXX_COMPILER", "c++"),
            "CC": ("CMAKE_C_COMPILER", "cc"),
            "NINJA": ("CMAKE_MAKE_PROGRAM", "ninja"),
        }
        cache = self.read_cache()
        overrides = []
        for name, (variable, fallback) in variables.items():
            if name in os.environ:
                executable = self.tool(name, fallback)
                if variable in cache and Path(cache[variable]).resolve() != Path(executable).resolve():
                    raise DevError(f"{variable} differs from {self.cache}. Use a separate preset for this toolchain.")
                overrides.append(f"-D{variable}={executable}")
        definitions = [f"-D{value}" for value in getattr(self.options, "define", [])]
        self.cmake("--preset", self.preset, "-B", self.directory, *overrides, *definitions)
        if not self.options.dry_run:
            self.record_execution_fingerprint()
            toolchain_state.stamp(self, DevError, configured=True)

    def ensure_configured(self):
        self.check_directory()
        if not self.cache.is_file() or getattr(self.options, "define", []):
            self.configure()
        elif not getattr(self, "_verified", False):
            toolchain_state.stamp(self, DevError)
        self._verified = True

    def build(self, target=None, *, configure=True):
        if configure:
            self.ensure_configured()
        else:
            self.check_directory()
        arguments = ["--build", self.directory, *self.jobs]
        if self.options.verbose:
            arguments.append("--verbose")
        if target:
            arguments.extend(("--target", target))
        self.cmake(*arguments)

    def clean(self):
        self.check_directory()
        if self.cache.is_file() or self.options.dry_run:
            self.build("clean", configure=False)

    def ninja_targets(self):
        cache = self.read_cache()
        executable = cache.get("CMAKE_MAKE_PROGRAM") or self.tool("NINJA", "ninja")
        data = self.run(executable, "-C", self.directory, "-t", "targets", "all", capture=True)
        return {line.rsplit(": ", 1)[0] for line in data.splitlines() if ": " in line}

    def inventory(self, selection):
        raw = self.ctest("--show-only=json-v1", *selection, capture=True)
        if self.options.dry_run:
            return "", []
        records = json.loads(raw).get("tests", [])
        return raw, records

    def selected_preparation(self, selection, *, list_only=False):
        if self.options.dry_run:
            print("Resolve discovered tests and native Ninja test_prep targets for the requested selection.")
            self.ctest("--show-only=json-v1", *selection)
            return "", []
        targets = self.ninja_targets()
        if "flashcards-test-discovery" in targets:
            labels = ("unit", "integration", "concurrency")
            suite = getattr(self.options, "suite", None)
            filter_name = getattr(self.options, "name", None) or ""
            exact = re.fullmatch(r"\^([A-Za-z0-9_-]+)\$", filter_name)
            named_native = exact and f"test_prep/{exact[1]}" in targets
            labels_may_discover = not suite or any(re.search(suite, label) for label in labels)
            if not named_native and labels_may_discover:
                self.build("flashcards-test-discovery", configure=False)

        raw, records = self.inventory(selection)
        if not records or list_only:
            return raw, records
        desired = set()
        for test in records:
            name = test["name"]
            exact = f"test_prep/{name}"
            if exact in targets:
                desired.add(exact)
            elif "flashcards-test-discovery" in targets and any(
                Path(arg.removeprefix("TEST_EXECUTABLE=")).name == "flashcards-core-tests"
                for arg in test.get("command", [])
            ):
                # CMake 4.4's GoogleTest module may use LaunchTest.cmake rather
                # than invoke the executable directly.
                desired.add("flashcards-test-discovery")
            else:
                print(f"No individual CMake preparation target for {name}; use test_prep/all.")
                desired = {"test_prep/all"}
                break
        if desired:
            self.cmake("--build", self.directory, *self.jobs, "--target", *sorted(desired))
        verified, resolved = self.inventory(selection)
        if {test["name"] for test in resolved} != {test["name"] for test in records}:
            raise DevError("CTest inventory changed while preparing a selection; rerun after configuring.")
        return verified, resolved

    def test(self, *, full=False):
        self.ensure_configured()
        tests = self.options
        selection = []
        if getattr(tests, "suite", None):
            selection.extend(("-L", tests.suite))
        if getattr(tests, "name", None):
            selection.extend(("-R", tests.name))
        list_only = getattr(tests, "list", False)
        failed = getattr(tests, "failed", False)
        repeat = getattr(tests, "repeat", None)
        resume = getattr(tests, "resume", False)
        if failed:
            if selection or repeat:
                raise DevError("--failed cannot be combined with a fresh filter or --repeat.")
            if not self.last_failed().is_file() or not self.last_failed().stat().st_size:
                print("There are no recorded failed CTest tests.")
                return
            names = [entry.partition(":")[2] for entry in self.last_failed().read_text().splitlines()]
            selection = ["-R", "^(" + "|".join(re.escape(name) for name in names if name) + ")$"]
        full_run = full or getattr(tests, "full", False)
        if (selection or list_only) and not full_run:
            inventory_text, records = self.selected_preparation(selection, list_only=list_only)
        else:
            if self.options.dry_run or "flashcards-test-discovery" in self.ninja_targets():
                self.cmake("--build", self.directory, *self.jobs, "--target",
                           "flashcards-test-discovery", "test_prep/all")
            else:
                self.build("test_prep/all", configure=False)
            inventory_text, records = self.inventory(selection)
        if not self.options.dry_run and not records:
            raise DevError("CTest inventory contains no tests for the current selection.")
        if list_only:
            if inventory_text:
                print(inventory_text, end="")
            return
        if getattr(tests, "prepare_only", False):
            return
        base = ["--output-on-failure", "--no-tests=error", *self.jobs, *selection]
        if repeat:
            base.extend(("--repeat", f"until-fail:{repeat}"))
        if resume:
            base.append("-F")
        prefix = ("failed-" if failed else "repeat-" if repeat else "resume-" if resume else
                  "selected-" if selection else "" if full_run else "incremental-")
        testing = self.directory / "Testing"
        if not self.options.dry_run:
            testing.mkdir(exist_ok=True)
            (testing / f"{prefix}inventory.json").write_text(inventory_text)
        report = ["--output-junit", testing / f"{prefix}results.xml"]
        if full_run or selection or repeat or resume:
            self.ctest(*base, *report)
            return
        supports_incremental = (self.options.dry_run or
                                "--out-of-date" in self.run(self.tool("CTEST", "ctest"), "--help", capture=True))
        if not supports_incremental:
            self.ctest(*base, *report)
            return
        if self.last_failed().is_file() and self.last_failed().stat().st_size:
            self.ctest("--output-on-failure", "--rerun-failed")
        base[1] = "--no-tests=ignore"
        self.ctest(*base, *report, "--out-of-date")

    def last_failed(self):
        return self.directory / "Testing" / "Temporary" / "LastTestsFailed.log"

    def install(self):
        arguments = []
        component = getattr(self.options, "component", None)
        self.ensure_configured()
        prepare = f"install_prep/{component or 'all'}"
        if self.options.dry_run or prepare in self.ninja_targets():
            self.build(prepare, configure=False)
        elif component == "runtime":
            self.build("flashcards-server", configure=False)
        else:
            self.build(configure=False)
        if component:
            arguments.extend(("--component", component))
        arguments.extend(("--prefix", self.options.prefix or self.directory / "install"))
        self.cmake("--install", self.directory, *arguments)

    def doctor(self):
        required = {"CMAKE": ("cmake", (4, 4, 2)), "CTEST": ("ctest", (4, 4, 2)),
                    "CXX": ("c++", (16, 2, 1)), "NINJA": ("ninja", (1, 11))}
        for name, (fallback, minimum) in required.items():
            program = self.tool(name, fallback)
            result = self.run(program, "--version", capture=True)
            if self.options.dry_run:
                continue
            version = re.search(r"\b(\d+(?:\.\d+)+)\b", result)
            if not version or tuple(map(int, version[1].split("."))) < minimum:
                raise DevError(f"{name} requires at least {'.'.join(map(str, minimum))}: {program}")
            print(f"{name} {version[1]} at {program}")
        print(f"Python {sys.version.split()[0]}")
        for name, fallback in (("CC", "cc"), ("GDB", "gdb"), ("CLANG_FORMAT", "clang-format"),
                               ("CLANG", "clang"), ("CLANG_TIDY", "clang-tidy"), ("DOXYGEN", "doxygen"), ("DOCKER", "docker")):
            print(f"{name} {shutil.which(os.environ.get(name, fallback)) or 'unavailable'}")
        self.configure()

    def benchmark(self):
        self.ensure_configured()
        self.clean()
        for label in ("clean", "incremental"):
            start = perf_counter()
            self.build(configure=False)
            print(f"{label} {perf_counter() - start:.3f} s")
