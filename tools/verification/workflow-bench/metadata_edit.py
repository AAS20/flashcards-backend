"""Measure an OFF metadata-only rebuild in a caller-supplied, disposable Git archive."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile

from build_matrix import run


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def summary(path):
    return json.loads(path.read_text())["paths"]["/health"]["get"]["summary"]


def rebuild(build, source, output):
    return run(["ninja", "-C", build, "-j", "2", "-d", "explain", "flashcards-openapi"], source, output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--revision", required=True)
    args = parser.parse_args()
    source, output = args.archive.resolve(strict=True), args.output.resolve()
    target = source / "src/controllers/health.cppm"
    if (source / ".git").exists() or not target.is_file() or source == output or output.is_relative_to(source):
        parser.error("use an extracted archive and a separate output directory")
    output.mkdir(parents=True, exist_ok=False)
    original = target.read_bytes()
    marker = '= http::Summary{ "Проверить готовность сервера и БД" }'.encode()
    changed = '= http::Summary{ "Проверить готовность сервера и БД (benchmark)" }'.encode()
    if original.count(marker) != 1:
        parser.error("expected exact original health metadata")
    with tempfile.TemporaryDirectory(prefix="workflow-metadata-") as work:
        build = Path(work) / "build"
        configure = run(
            ["cmake", "-S", source, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
             "-DFLASHCARDS_BUILD_TESTS=OFF", "-DFLASHCARDS_BUILD_HTTP=OFF",
             "-DFLASHCARDS_ENABLE_CQRS_WORKFLOW=OFF", "-DFLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER=OFF",
             "-DCQRS_ENABLE_EXECUTION=OFF"],
            source, output / "configure.log",
        )
        clean = rebuild(build, source, output / "clean.log")
        noop = rebuild(build, source, output / "noop.log")
        if "no work to do" not in (output / "noop.log").read_text():
            raise RuntimeError("baseline no-op triggered build actions")

        def generate(name):
            path = output / f"{name}.json"
            subprocess.run([build / "flashcards-openapi", source / "docs/openapi-info.json", path], check=True)
            return path

        base = generate("baseline")
        try:
            target.write_bytes(original.replace(marker, changed, 1))
            edit = rebuild(build, source, output / "edit.log")
            generated = generate("changed")
            if summary(generated) != summary(base) + " (benchmark)" or sha(generated) == sha(base):
                raise RuntimeError("metadata change was not observed by the rebuilt generator")
        finally:
            target.write_bytes(original)
        restored = rebuild(build, source, output / "restore.log")
        if sha(generate("restored")) != sha(base):
            raise RuntimeError("generator did not return to exact baseline bytes")
        commands = re.findall(r"^\[\d+/\d+\] (.*)$", (output / "edit.log").read_text(), re.MULTILINE)
        objects = [command for command in commands if command.startswith("Building CXX object")]
        result = {
            "revision": args.revision, "jobs": 2, "configure_s": configure, "clean_s": clean,
            "noop_s": noop, "edit_s": edit, "restore_s": restored, "edit_actions": len(commands),
            "edit_objects": objects, "baseline_sha256": sha(base), "changed_sha256": sha(generated),
            "source_restored": sha(target) == hashlib.sha256(original).hexdigest(),
        }
        (output / "report.json").write_text(json.dumps(result, indent=2) + "\n")
        print(json.dumps(result))


if __name__ == "__main__":
    main()
