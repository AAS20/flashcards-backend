"""Exercise isolated copies with only their declared installed dependencies."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
DECLARATION = re.compile(r"flashcards_install_module_library\(([^)]+)\)")
SMOKE = {
    "http": "http-descriptor-library",
    "cqrs_execution": "cqrs-execution-scheduled",
    "cqrs_workflow": "workflow-registered",
    "cqrs_workflow_execution": "workflow-async",
}


def declared_dependencies():
    manifest = {}
    for path in sorted((ROOT / "libs").glob("*/CMakeLists.txt")):
        values = DECLARATION.search(path.read_text())
        if not values:
            raise RuntimeError(f"No module package metadata in {path.name}")
        name, *requirements = values[1].split()
        if path.parent.name != name or name in manifest:
            raise RuntimeError(f"Invalid package declaration: {name}")
        manifest[name] = tuple(requirements)
    return manifest


def dependency_order(manifest, package):
    visited = set()
    active = set()
    ordered = []

    def visit(name):
        if name in active:
            raise RuntimeError(f"Package dependency cycle through {name}")
        if name in visited:
            return
        if name not in manifest:
            raise RuntimeError(f"Undeclared package dependency: {name}")
        active.add(name)
        for dependency in manifest[name]:
            visit(dependency)
        active.remove(name)
        visited.add(name)
        ordered.append(name)
    visit(package)
    return ordered


def main():
    manifest = declared_dependencies()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cmake")
    parser.add_argument("compiler")
    parser.add_argument("library", choices=manifest)
    parser.add_argument("--provider", type=Path)
    args = parser.parse_args()
    packages = dependency_order(manifest, args.library)
    if "cqrs_execution" in packages and args.provider is None:
        parser.error("this source copy needs the explicitly chosen stdexec provider")
    smoke = SMOKE.get(args.library, f"{args.library}-library")
    with tempfile.TemporaryDirectory(prefix="flashcards-standalone-") as directory:
        work = Path(directory)
        prefix = work / "dependency prefix"
        for package in packages:
            source = work / f"{package} source"
            build = work / f"{package} build"
            last = package == args.library
            shutil.copytree(ROOT / "libs" / package, source)
            settings = [f"-DCQRS_STDEXEC_SOURCE_DIR={args.provider}"] if package in ("cqrs_execution", "cqrs_workflow_execution") else []
            subprocess.run(
                [args.cmake, "-S", source, "-B", build, "-G", "Ninja",
                 f"-DCMAKE_CXX_COMPILER={args.compiler}", f"-DFLASHCARDS_BUILD_TESTS={'ON' if last else 'OFF'}",
                 f"-DCMAKE_PREFIX_PATH={prefix}", "-DCMAKE_BUILD_TYPE=Release", *settings], check=True,
            )
            # CTest runs one smoke case here; the library's full suite has its own build.
            target = ["--target", f"test_prep/{smoke}"] if last else []
            subprocess.run([args.cmake, "--build", build, "--parallel", "2", *target], check=True)
            if not last:
                subprocess.run([args.cmake, "--install", build, "--prefix", prefix,
                                "--component", "development"], check=True)
        ctest = Path(args.cmake).with_name("ctest")
        subprocess.run(
            [ctest, "--test-dir", build, "--output-on-failure", "--no-tests=error", "-R", f"^{smoke}$"],
            check=True,
        )


if __name__ == "__main__":
    main()
