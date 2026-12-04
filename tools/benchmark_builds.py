"""Controlled local/no-network CMake comparison in disposable source copies."""
import argparse
from datetime import datetime, timezone
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tarfile
import tempfile
from time import perf_counter


def measure(arguments, logfile):
    started = perf_counter()
    with logfile.open("w") as log:
        subprocess.run(arguments, stdout=log, stderr=subprocess.STDOUT, check=True)
    content = logfile.read_text(errors="replace")
    return {"seconds": round(perf_counter() - started, 4),
            "ninja_actions": sum(line.startswith("[") for line in content.splitlines()),
            "no_work": "ninja: no work to do." in content,
            "log": logfile.name}


def archive(repository, reference, destination):
    data = subprocess.run(("git", "-C", repository, "archive", "--format=tar", reference),
                          capture_output=True, check=True).stdout
    with tarfile.open(fileobj=io.BytesIO(data)) as archive_file:
        archive_file.extractall(destination, filter="data")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", required=True)
    parser.add_argument("--candidate", default="HEAD")
    parser.add_argument("--samples", type=int, default=3)
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.samples < 1 or args.jobs < 1:
        parser.error("samples and jobs must be positive")
    root = Path(__file__).resolve().parents[1]
    args.output.mkdir(parents=True, exist_ok=True)
    cmake = shutil.which(os.getenv("CMAKE", "cmake"))
    compiler = shutil.which(os.getenv("CXX", "g++"))
    if not cmake or not compiler:
        parser.error("CMake and GNU C++ must be on PATH")

    references = (("baseline", args.baseline), ("candidate", args.candidate))
    identity = {label: subprocess.check_output(("git", "-C", root, "rev-parse", reference), text=True).strip()
                for label, reference in references}
    def version(program):
        return subprocess.check_output((program, "--version"), text=True).splitlines()[0]
    def load():
        return list(os.getloadavg()) if hasattr(os, "getloadavg") else None

    journal = args.output / "samples.json"
    journal_key = {"identity": identity, "jobs": args.jobs, "compiler": version(compiler), "cmake": version(cmake)}
    samples = {label: [] for label, _ in references}
    if journal.exists():
        record = json.loads(journal.read_text())
        if record["key"] != journal_key:
            parser.error("benchmark journal uses different inputs; select another output directory")
        samples = record["samples"]

    def save_samples():
        pending = journal.with_suffix(".tmp")
        pending.write_text(json.dumps({"key": journal_key, "samples": samples}, indent=2) + "\n")
        pending.replace(journal)

    with tempfile.TemporaryDirectory(prefix="flashcards-benchmark-") as work:
        sources = {}
        for label, reference in references:
            path = Path(work) / label
            archive(root, reference, path)
            sources[label] = path

        def build(label, trial):
            source = sources[label]
            out = Path(work) / f"{label}-{trial}"
            tag = f"{label}-{trial}"
            records = {"load_before": load()}
            records["configure"] = measure([cmake, "-S", source, "-B", out, "-G", "Ninja",
                f"-DCMAKE_CXX_COMPILER={compiler}", "-DCMAKE_BUILD_TYPE=Release",
                "-DFLASHCARDS_BUILD_TESTS=OFF", "-DFLASHCARDS_BUILD_HTTP=OFF"], args.output / f"{tag}-configure.log")
            command = [cmake, "--build", out, "--parallel", str(args.jobs), "--target", "flashcards-core", "--", "-d", "explain"]
            records["clean"] = measure(command, args.output / f"{tag}-clean.log")
            records["noop"] = measure(command, args.output / f"{tag}-noop.log")
            files = sorted(out.rglob("*discovery.cppm"))
            records["generated_sha256"] = {file.name: hashlib.sha256(file.read_bytes()).hexdigest() for file in files}
            for stage, name in (("implementation", "src/domain.cpp"), ("interface", "src/requests.cppm"),
                                ("annotations", "src/handlers/decks.cppm")):
                path = source / name
                if not path.is_file():
                    records[stage] = {"status": "NOT_APPLICABLE", "file": name}
                    continue
                original = path.read_bytes()
                try:
                    path.write_bytes(original + b"\n// isolated compile invalidation marker\n")
                    records[stage] = measure(command, args.output / f"{tag}-{stage}.log")
                finally:
                    path.write_bytes(original)
                measure(command, args.output / f"{tag}-{stage}-restore.log")
            records["load_after"] = load()
            shutil.rmtree(out)
            return records

        for trial in range(1, args.samples + 1):
            order = tuple(samples) if trial % 2 else tuple(reversed(samples))
            for label in order:
                if len(samples[label]) >= trial:
                    continue
                print(f"{label} sample {trial}", flush=True)
                samples[label].append(build(label, trial))
                save_samples()

    aggregate = {}
    for label, entries in samples.items():
        aggregate[label] = {}
        for phase in ("configure", "clean", "noop", "implementation", "interface", "annotations"):
            values = [entry[phase]["seconds"] for entry in entries if "seconds" in entry[phase]]
            if values:
                aggregate[label][phase] = {"median": statistics.median(values), "min": min(values), "max": max(values)}
    report = {"utc": datetime.now(timezone.utc).isoformat(), "identity": identity,
              "compiler": version(compiler), "cmake": version(cmake), "host": platform.machine(),
              "jobs": args.jobs, "target": "flashcards-core", "configuration": "Release, HTTP/tests OFF",
              "scope": "Source invalidation only; annotation checks use a semantically inert edit.",
              "samples": samples, "aggregate_seconds": aggregate}
    (args.output / "report.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
