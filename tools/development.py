"""Build and test operations for the Flashcards development entry point."""
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
from time import perf_counter

ROOT = Path(__file__).resolve().parents[1]
PRESETS = ("debug", "release", "relwithdebinfo", "asan", "ubsan", "tsan", "ci")


class DevError(Exception):
    """A local configuration error that can be corrected by the developer."""


class Build:
    def __init__(self, options):
        self.options = options
        self.preset = getattr(options, "preset", "debug")
        self.directory = ROOT / "build" / self.preset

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

    def ensure_configured(self):
        self.check_directory()
        if not self.cache.is_file() or getattr(self.options, "define", []):
            self.configure()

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

    def test(self, *, full=False):
        self.build("test_prep/all")
        tests = self.options
        selection = []
        if getattr(tests, "suite", None):
            selection.extend(("-L", tests.suite))
        if getattr(tests, "name", None):
            selection.extend(("-R", tests.name))
        if getattr(tests, "list", False):
            self.ctest("--show-only=json-v1", *selection)
            return
        base = ["--output-on-failure", "--no-tests=error", *self.jobs, *selection]
        if getattr(tests, "repeat", None):
            base.extend(("--repeat", f"until-fail:{tests.repeat}"))
        if getattr(tests, "resume", False):
            self.ctest(*base, "-F")
            return
        if getattr(tests, "failed", False):
            self.ctest(*base, "--rerun-failed")
            return
        full_run = full or getattr(tests, "full", False) or getattr(tests, "repeat", None)
        prefix = "selected-" if selection else ("" if full_run else "incremental-")
        inventory_text = self.ctest("--show-only=json-v1", *selection, capture=True)
        if not self.options.dry_run:
            testing = self.directory / "Testing"
            testing.mkdir(exist_ok=True)
            inventory = json.loads(inventory_text)
            if not inventory.get("tests"):
                raise DevError("CTest inventory contains no tests for the current selection.")
            (testing / f"{prefix}inventory.json").write_text(inventory_text)
        report = ["--output-junit", self.directory / "Testing" / f"{prefix}results.xml"]
        if full_run:
            self.ctest(*base, *report)
            return
        # Incremental selection does not overwrite a known failure with a skip.
        if self.last_failed().is_file() and self.last_failed().stat().st_size:
            self.ctest("--output-on-failure", "--rerun-failed")
        self.ctest(*base, *report, "--out-of-date", "--no-tests=ignore")

    def last_failed(self):
        return self.directory / "Testing" / "Temporary" / "LastTestsFailed.log"

    def install(self):
        arguments = []
        component = getattr(self.options, "component", None)
        self.build(f"install_prep/{component or 'all'}")
        if component:
            arguments.extend(("--component", component))
        arguments.extend(("--prefix", self.options.prefix or self.directory / "install"))
        self.cmake("--install", self.directory, *arguments)

    def doctor(self):
        required = {"CMAKE": ("cmake", (4, 5)), "CTEST": ("ctest", (4, 5)),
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
