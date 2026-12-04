"""Packaging, formatting, and analysis for Flashcards sources."""
import gzip
import io
import json
import os
from pathlib import Path
import re
import shlex
import stat
import subprocess
import sys
import tarfile
import tempfile

from development import DevError, ROOT
from vertical_format import format_cpp

SUITES = {"cqrs": "libs/cqrs", "serialization": "libs/serialization",
          "validation": "libs/validation", "backend": "src"}
SUFFIXES = {".cpp", ".cppm", ".h", ".hpp"}


def sources(build, *, changed=False, suite=None):
    if (ROOT / ".git").exists():
        def git(*arguments):
            return subprocess.run(["git", *arguments], cwd=ROOT, check=True,
                                  text=True, capture_output=True).stdout

        if changed:
            names = git("diff", "--name-only", "-z", "HEAD", "--")
            names += git("ls-files", "--others", "--exclude-standard", "-z")
        else:
            names = git("ls-files", "--cached", "--others", "--exclude-standard", "-z")
        paths = {ROOT / name for name in names.split("\0") if name}
    elif changed:
        raise DevError("Changed-file selection requires a Git checkout.")
    else:
        paths = {path for folder in ("src", "libs", "tests", "tools", "examples") for path in (ROOT / folder).rglob("*")}
    return [path for path in sorted(paths) if path.suffix in SUFFIXES and path.is_file()
            and (not suite or path.is_relative_to(ROOT / SUITES[suite]))]


def write_formatted(path, data):
    """Replace only a validated buffer, retaining the original file mode."""
    mode = stat.S_IMODE(path.stat().st_mode)
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=f".{path.name}.", delete=False) as output:
        temporary = Path(output.name)
        try:
            output.write(data)
            output.flush()
            os.fchmod(output.fileno(), mode)
            os.replace(temporary, path)
        finally:
            temporary.unlink(missing_ok=True)


def format_sources(build):
    formatter = build.tool("CLANG_FORMAT", "clang-format")
    clang = build.tool("CLANG", "clang")
    options = build.options
    paths = sources(build, changed=options.changed)
    if options.dry_run:
        for path in paths:
            print(f"Format {path.relative_to(ROOT)}")
        return
    if options.check:
        build.run(sys.executable, ROOT / "tests" / "format_golden.py", formatter, clang)
    differences = []
    for path in paths:
        try:
            formatted = format_cpp(path, formatter, clang)
        except ValueError as error:
            raise DevError(str(error)) from error
        if formatted != path.read_bytes():
            if options.check:
                differences.append(path.relative_to(ROOT))
            else:
                write_formatted(path, formatted)
    if differences:
        raise DevError("Formatting differs in:\n" + "\n".join(map(str, differences)))


def lint(build):
    build.build()
    if build.options.engine == "gcc":
        gcc_analyzer(build)
        return
    tidy = build.tool("CLANG_TIDY", "clang-tidy")
    paths = sources(build, changed=build.options.changed, suite=build.options.suite)
    failures = []
    for path in paths:
        try:
            build.run(tidy, f"-p={build.directory}", path)
        except subprocess.CalledProcessError as failure:
            failures.append((path, failure.returncode))
    if failures:
        raise DevError(f"clang-tidy failed for {len(failures)}/{len(paths)} translation units: "
                       + ", ".join(str(path.relative_to(ROOT)) for path, _ in failures))


def gcc_analyzer(build):
    """Analyze implementation TUs with their real GCC module-mapper inputs."""
    options = build.options
    candidates = {path for path in sources(build, changed=options.changed, suite=options.suite)
                  if path.suffix == ".cpp" and path.is_relative_to(ROOT / "src")}
    if options.dry_run:
        for path in sorted(candidates):
            print(f"GCC analyzer: {path.relative_to(ROOT)}")
        return
    entries = json.loads((build.directory / "compile_commands.json").read_text())
    selected = {Path(entry["file"]).resolve(): entry for entry in entries
                if Path(entry["file"]).resolve() in candidates}
    with tempfile.TemporaryDirectory(prefix="flashcards-analyzer-") as directory:
        for path, entry in sorted(selected.items()):
            original = entry.get("arguments") or shlex.split(entry["command"])
            arguments = []
            skip = False
            for argument in original:
                if skip:
                    skip = False
                elif argument in {"-o", "-MT", "-MF", "-MQ"}:
                    skip = True
                elif argument not in {"-MD", "-MMD"} and not argument.startswith("-fdeps-"):
                    arguments.append(argument)
            try:
                build.run(*arguments, "-O0", "-fanalyzer", "-Werror", "-fdiagnostics-path-format=none",
                          "-o", Path(directory) / "analysis.o",
                          cwd=entry["directory"])
            except subprocess.CalledProcessError:
                print(f"GCC analyzer failed for {path.relative_to(ROOT)}", flush=True)
                raise
    if selected:
        print(f"GCC analyzer verified {len(selected)} backend implementation translation units.")
    elif options.changed:
        print("No changed backend implementation translation units selected for GCC analysis.")
    else:
        raise DevError("No requested GCC analyzer implementation translation units were found.")


def metrics(build):
    records = []
    for path in sources(build):
        lines = path.read_text().splitlines()
        records.append({
            "file": str(path.relative_to(ROOT)),
            "lines": len(lines),
            "nonblank": sum(bool(line.strip()) for line in lines),
            "lines_over_120_columns": sum(len(line) > 120 for line in lines),
            "branch_keywords_approx": sum(len(re.findall(r"\b(?:if|for|while|case|catch)\b", line)) for line in lines),
        })
    records.sort(key=lambda item: (-item["lines"], item["file"]))
    result = {
        "files": len(records),
        "total_source_lines": sum(record["lines"] for record in records),
        "review_threshold": 350,
        "files_over_review_threshold": [record["file"] for record in records if record["lines"] > 350],
        "largest_files": records[:10],
        "note": "Branch keyword counts are approximations, not measured function complexity.",
    }
    print(json.dumps(result, indent=2))


def package(build):
    output = (Path(build.options.output) if build.options.output else ROOT / "build" / "dist" / "flashcards-source.tar.gz")
    if build.options.dry_run:
        print(f"git archive HEAD | gzip -> {output}")
        return
    if output.is_symlink() or output.parent.resolve() != output.parent.absolute():
        raise DevError("Archive output cannot traverse a symbolic link.")
    if output.exists() and not build.options.overwrite:
        raise DevError(f"Archive already exists: {output}; use --overwrite explicitly.")
    archive = subprocess.run(["git", "archive", "--format=tar", "--prefix=flashcards/", "HEAD"],
                             cwd=ROOT, check=True, capture_output=True).stdout
    output.parent.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(archive)) as bundle:
        names = bundle.getnames()
        if not {"flashcards/CMakeLists.txt", "flashcards/CMakePresets.json", "flashcards/dev"} <= set(names):
            raise DevError("Expected build and development files are missing from the archive.")
        excluded = {"build", ".idea", ".git", "__pycache__", "_deps", "node_modules"}
        for member in bundle.getmembers():
            path = Path(member.name)
            unsafe = (path.is_absolute() or ".." in path.parts or not path.parts or path.parts[0] != "flashcards"
                      or not (member.isfile() or member.isdir()))
            if unsafe or excluded.intersection(path.parts) or path.suffix in {".gcm", ".pcm", ".db", ".pem", ".key"}:
                raise DevError(f"Unexpected archive entry: {path}")
    with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as destination:
        pending = Path(destination.name)
        destination.write(gzip.compress(archive, mtime=0))
    try:
        if build.options.overwrite:
            pending.replace(output)
        else:
            os.link(pending, output)
    finally:
        pending.unlink(missing_ok=True)
    print(output.resolve())


def write_graph(output, content):
    """Publish a complete graph atomically without replacing an existing entry."""
    parent = output.parent.absolute()
    if parent.resolve(strict=True) != parent or output.is_symlink():
        raise DevError("Graph output cannot traverse a symbolic link.")
    if output.exists():
        raise DevError(f"Graph output already exists: {output}")
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=parent,
                                     prefix=".workflow-graph-", delete=False) as handle:
        pending = Path(handle.name)
        try:
            handle.write(content)
            handle.flush()
            os.fsync(handle.fileno())
            try:
                os.link(pending, output)
            except FileExistsError as error:
                raise DevError(f"Graph output already exists: {output}") from error
        finally:
            pending.unlink()


def documentation(build):
    doxygen = build.tool("DOXYGEN", "doxygen")
    if build.options.dry_run:
        print(f"{doxygen} Doxyfile -> {ROOT / 'build' / 'documentation'}")
        return
    destination = ROOT / "build" / "documentation"
    destination.mkdir(parents=True, exist_ok=True)
    configuration = destination / "Doxyfile"
    configuration.write_text((ROOT / "Doxyfile").read_text()
                             + f'\nOUTPUT_DIRECTORY = "{destination}"\n')
    build.run(doxygen, configuration)
    from documentation_links import finalize
    finalize(destination / "html", ROOT)
