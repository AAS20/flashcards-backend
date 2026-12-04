"""Generate and validate the standalone CMake support snapshots."""
import argparse
import hashlib
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
LIBRARIES = ("reflection", "errors", "injection", "mapping", "http", "openapi", "sqlite_mapping", "cqrs", "serialization", "validation",
             "cqrs_execution", "cqrs_workflow", "cqrs_workflow_execution")
FILES = (
    "Cxx26.cmake",
    "RelativeSanitizerSource.py",
    "InstallModuleLibrary.cmake",
    "ModuleLibraryConfig.cmake.in",
    "NegativeTests.cmake",
    "VerifyCompileFailure.cmake",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Report drift without writing.")
    check = parser.parse_args().check
    contents = {name: (ROOT / "cmake" / name).read_bytes() for name in FILES}
    contents["SHA256SUMS"] = "".join(
        f"{hashlib.sha256(data).hexdigest()}  {name}\n"
        for name, data in contents.items()
    ).encode()
    changed = []
    for library in LIBRARIES:
        destination = ROOT / "libs" / library / "cmake"
        if not check:
            destination.mkdir(parents=True, exist_ok=True)
        for name, data in contents.items():
            path = destination / name
            if path.is_file() and path.read_bytes() == data:
                continue
            changed.append(path.relative_to(ROOT))
            if not check:
                path.write_bytes(data)
    if check and changed:
        for path in changed:
            print(f"Out-of-sync support file: {path}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
