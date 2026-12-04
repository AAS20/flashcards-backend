"""Build and execute consumer projects in a fresh tree for each integration mode."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile


BMI_GLOBS = ("*.bmi", "*.gcm", "*.pcm", "*.ifc")


def has_bmi(directory):
    return any(path.is_file() for extension in BMI_GLOBS for path in directory.rglob(extension))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("source", "fetch", "installed"))
    parser.add_argument("cmake")
    parser.add_argument("compiler")
    parser.add_argument("provider", type=Path)
    options = parser.parse_args()
    source = Path(__file__).resolve().parents[1]

    with tempfile.TemporaryDirectory(prefix=f"flashcards-{options.mode}-") as temporary:
        directory = Path(temporary)
        prefix = directory / "prefix with spaces"
        build = directory / "build"
        consumer = source / "tests/consumer"
        source_arg = [f"-DFLASHCARDS_SOURCE={source}"]
        if options.mode == "installed":
            origin = directory / "original install"
            subprocess.run([options.cmake, "--install", options.provider, "--prefix", origin,
                            "--component", "development"], check=True)
            origin.rename(prefix)
            if has_bmi(prefix):
                raise RuntimeError("A compiler-specific BMI was included in the package.")
            configs = list(prefix.rglob("*.cmake"))
            for name in ("reflection", "errors", "cqrs", "serialization", "validation"):
                if not any(path.name == f"{name}Config.cmake" for path in configs):
                    raise RuntimeError(f"Installed configuration missing: {name}")
            cache = (options.provider / "CMakeCache.txt").read_text()
            home_prefix = "CMAKE_HOME_DIRECTORY:INTERNAL="
            original = next(line.removeprefix(home_prefix) for line in cache.splitlines()
                            if line.startswith(home_prefix))
            forbidden = {str(origin), str(source), str(options.provider.resolve()), original}
            sources = [path for extension in ("*.cppm", "*.ixx") for path in prefix.rglob(extension)]
            if not sources:
                raise RuntimeError("The package did not install its module source files.")
            for metadata in [*configs, *sources]:
                if any(value in metadata.read_text() for value in forbidden):
                    raise RuntimeError(f"Unrelocatable metadata in {metadata.relative_to(prefix)}")
            archives = list(prefix.rglob("*.a"))
            if not archives:
                raise RuntimeError("The package did not install its static libraries.")
            path_markers = [(value.rstrip("/") + "/").encode() for value in forbidden]
            for archive in archives:
                data = archive.read_bytes()
                if any(marker in data for marker in path_markers):
                    raise RuntimeError(f"Original build paths in {archive.relative_to(prefix)}")
            print(f"Relocated {len(configs)} CMake files, {len(sources)} module sources and "
                  f"{len(archives)} static archives; no original paths or BMI.", flush=True)
            consumer = directory / "consumer source"
            shutil.copytree(source / "tests/consumer", consumer)
            source_arg = []

        subprocess.run([options.cmake, "-S", consumer, "-B", build, "-G", "Ninja",
                        f"-DCONSUMPTION={options.mode}", f"-DCMAKE_CXX_COMPILER={options.compiler}",
                        f"-DCMAKE_PREFIX_PATH={prefix}", *source_arg,
                        "-DFETCHCONTENT_FULLY_DISCONNECTED=ON", "-DCMAKE_BUILD_TYPE=Release"], check=True)
        subprocess.run([options.cmake, "--build", build, "--parallel", "2"], check=True)
        if options.mode == "installed":
            if not has_bmi(build):
                raise RuntimeError("Consumer build did not create its own module interfaces.")
        subprocess.run([build / "consumer"], check=True)


if __name__ == "__main__":
    main()
