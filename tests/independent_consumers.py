"""Build and execute consumer projects in a fresh tree for each integration mode."""
import argparse
from pathlib import Path
import subprocess
import tempfile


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
        if options.mode == "installed":
            subprocess.run([options.cmake, "--install", options.provider, "--prefix", prefix,
                            "--component", "development"], check=True)
            if list(prefix.rglob("*.gcm")) or list(prefix.rglob("*.pcm")):
                raise RuntimeError("A compiler-specific BMI was included in the package.")
        subprocess.run([options.cmake, "-S", source / "tests/consumer", "-B", build, "-G", "Ninja",
                        f"-DCONSUMPTION={options.mode}", f"-DCMAKE_CXX_COMPILER={options.compiler}",
                        f"-DCMAKE_PREFIX_PATH={prefix}", f"-DFLASHCARDS_SOURCE={source}",
                        "-DCMAKE_BUILD_TYPE=Release"], check=True)
        subprocess.run([options.cmake, "--build", build, "--parallel", "2"], check=True)
        subprocess.run([build / "consumer"], check=True)


if __name__ == "__main__":
    main()
