"""Exercise exactly one optional public package from source, offline FetchContent or a relocated install."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

from independent_consumers import has_bmi


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("source", "fetch", "installed"))
    parser.add_argument("cmake")
    parser.add_argument("compiler")
    parser.add_argument("source", type=Path)
    parser.add_argument("build", type=Path)
    parser.add_argument("--provider", type=Path)
    parser.add_argument("--feature", required=True, choices=("execution", "workflow", "workflow-sender"))
    args = parser.parse_args()
    packages = ["reflection", "cqrs"]
    if args.feature != "workflow":
        if not args.provider:
            parser.error("the sender modes require a provider")
        packages.append("cqrs_execution")
    if args.feature != "execution":
        packages.extend(["errors", "cqrs_workflow"])
    if args.feature == "workflow-sender":
        packages.append("cqrs_workflow_execution")
    with tempfile.TemporaryDirectory(prefix="cqrs consumer with spaces ") as work:
        root = Path(work)
        isolated = root / "consumer"
        shutil.copytree(Path(__file__).with_name("optional-consumer"), isolated)
        build = root / "build"
        prefix = root / "prefix"
        archives = root / "libraries"
        if args.mode == "installed":
            origin = root / "original-install"
            for package in packages:
                subprocess.run([args.cmake, "--install", str(args.build / "libs" / package),
                                "--prefix", str(origin), "--component", "development"], check=True)
            origin.rename(prefix)
            configs = list(prefix.rglob("*.cmake"))
            assert any(item.name == packages[-1] + "Config.cmake" for item in configs), "missing package metadata"
            forbidden = (str(origin), str(args.source), str(args.build))
            for config in configs:
                assert not any(path in config.read_text() for path in forbidden), config
            if has_bmi(prefix):
                raise RuntimeError("ABI-bound modules must not be copied")
        else:
            for name in packages:
                shutil.copytree(args.source / "libs" / name, archives / name,
                                ignore=shutil.ignore_patterns("build", "__pycache__", ".git"))
        subprocess.run([args.cmake, "-S", str(isolated), "-B", str(build), "-G", "Ninja",
                        f"-DCMAKE_CXX_COMPILER={args.compiler}", f"-DMODE={args.mode}",
                        f"-DLIBRARIES={archives}", f"-DCMAKE_PREFIX_PATH={prefix}",
                        f"-DFEATURE={args.feature}", "-DPACKAGES=" + ";".join(packages), "-DFETCHCONTENT_FULLY_DISCONNECTED=ON",
                        *([f"-DCQRS_STDEXEC_SOURCE_DIR={args.provider}"] if args.provider else [])],
                       check=True)
        subprocess.run([args.cmake, "--build", str(build), "--parallel", "2"], check=True)
        if args.mode == "installed" and not has_bmi(build):
            raise RuntimeError("Relocated consumer did not produce its own module interfaces")
        subprocess.run([str(build / "consumer")], check=True)


if __name__ == "__main__":
    main()
