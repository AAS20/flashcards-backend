"""Record and protect a CMake/Ninja build's effective toolchain identity."""
from contextlib import contextmanager
import fcntl
import hashlib
import json
from pathlib import Path
import re
import tempfile


def file_hash(path):
    if not path or not Path(path).is_file():
        return None
    digest = hashlib.sha256()
    with Path(path).open("rb") as file:
        for chunk in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def lock_path(directory):
    return directory / ".flashcards.lock"


@contextmanager
def lock_build(build, error):
    if build.options.dry_run:
        yield
        return
    build.check_directory()
    build.directory.mkdir(parents=True, exist_ok=True)
    path = lock_path(build.directory)
    if path.is_symlink():
        raise error(f"Build lock cannot be a symbolic link: {path}")
    with path.open("a+b") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError as reason:
            raise error(f"Another command is using the {build.preset} build.") from reason
        yield


def executable_details(build, value, *query):
    executable = str(Path(value).resolve(strict=True))
    status = Path(executable).stat()
    return {
        "path": executable,
        "size": status.st_size,
        "mtime_ns": status.st_mtime_ns,
        "version": build.run(executable, *query, capture=True).strip().splitlines()[0],
    }


BOOL_CONFIG = {"FLASHCARDS_BUILD_HTTP", "FLASHCARDS_BUILD_TESTS", "CQRS_ENABLE_EXECUTION",
               "FLASHCARDS_ENABLE_CQRS_WORKFLOW", "FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER"}


def normalize_configuration(configuration):
    return {name: ((value is True or str(value).upper() in {"ON", "TRUE", "YES", "1"}) if name in BOOL_CONFIG else value)
            for name, value in configuration.items()}


def identity(build, cache, error):
    cmake = executable_details(build, build.tool("CMAKE", "cmake"), "--version")
    ctest = executable_details(build, build.tool("CTEST", "ctest"), "--version")
    def version(item):
        found = re.search(r"\b(\d+)\.(\d+)\.(\d+)", item["version"])
        if not found:
            raise error(f"Cannot identify version for {item['path']}.")
        return tuple(map(int, found.groups()))
    if min(version(cmake), version(ctest)) < (4, 4, 2) or version(cmake)[:2] != version(ctest)[:2]:
        raise error("CMake and CTest must use compatible versions >= 4.4.2 from the same toolchain.")

    compiler_path = cache.get("CMAKE_CXX_COMPILER")
    if not compiler_path:
        raise error("No C++ compiler found in the configured CMake cache.")
    cxx = executable_details(build, compiler_path, "--version")
    cxx["sha256"] = file_hash(cxx["path"])
    stdlib = build.run(cxx["path"], "-print-file-name=libstdc++.so", capture=True).strip()
    cxx["stdlib"] = str(Path(stdlib).resolve()) if Path(stdlib).is_absolute() else stdlib
    cxx["target"] = build.run(cxx["path"], "-dumpmachine", capture=True).strip()
    configured_ninja = cache.get("CMAKE_MAKE_PROGRAM") or build.tool("NINJA", "ninja")
    ninja = executable_details(build, configured_ninja, "--version")

    for env, key, fallback in (("CXX", "CMAKE_CXX_COMPILER", "c++"),
                               ("CC", "CMAKE_C_COMPILER", "cc"),
                               ("NINJA", "CMAKE_MAKE_PROGRAM", "ninja")):
        import os
        if env in os.environ and key in cache:
            requested = Path(build.tool(env, fallback)).resolve()
            if requested != Path(cache[key]).resolve():
                raise error(f"{env} does not match the configured {build.preset} toolchain; use a different build.")
    flags = {key: hashlib.sha256(value.encode()).hexdigest() for key, value in cache.items()
             if key.startswith(("CMAKE_CXX_FLAGS", "CMAKE_C_FLAGS", "CMAKE_EXE_LINKER_FLAGS"))}
    toolchain = cache.get("CMAKE_TOOLCHAIN_FILE", "")
    return {
        "source": cache.get("CMAKE_HOME_DIRECTORY"), "build": str(build.directory),
        "generator": cache.get("CMAKE_GENERATOR"), "preset": build.preset,
        "cmake": cmake, "ctest": ctest, "compiler": cxx, "ninja": ninja,
        "toolchain_sha256": file_hash(toolchain), "flags_sha256": flags,
        "configuration": normalize_configuration({key: cache.get(key) for key in ("CMAKE_BUILD_TYPE", "FLASHCARDS_SANITIZER",
                         "FLASHCARDS_BUILD_HTTP", "FLASHCARDS_BUILD_TESTS", "CQRS_ENABLE_EXECUTION",
                         "CQRS_EXECUTION_SELECTED_PROVIDER", "CQRS_EXECUTION_RESOLVED_INPUT",
                         "FLASHCARDS_ENABLE_CQRS_WORKFLOW", "FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER")}),
    }


def stamp(build, error, *, configured=False):
    if build.options.dry_run:
        return
    cache = build.read_cache()
    if not cache:
        return
    current = identity(build, cache, error)
    path = build.directory / "toolchain-fingerprint.json"
    if path.is_symlink():
        raise error(f"Toolchain fingerprint cannot be a symbolic link: {path}")
    encoded = json.dumps(current, indent=2, sort_keys=True) + "\n"
    if path.is_file():
        before = json.loads(path.read_text())
        raw_config = before.get("configuration", {})
        before["configuration"] = normalize_configuration(raw_config)
        previous_compiler = before.get("compiler", {})
        current_without_digest = {key: value for key, value in current["compiler"].items() if key != "sha256"}
        upgrading = "sha256" not in previous_compiler and previous_compiler == current_without_digest
        if upgrading:
            # Older fingerprints cannot reconstruct a digest. Upgrade only
            # when all compiler metadata the old format knew is identical.
            before["compiler"] = {**previous_compiler, "sha256": current["compiler"]["sha256"]}
        if before == current and not upgrading:
            return
        toolkeys = ("compiler", "cmake", "ctest", "generator", "toolchain_sha256", "ninja")
        if any(before.get(key) != current.get(key) for key in toolkeys) or (before != current and not configured):
            raise error(f"The {build.preset} toolchain changed. Use a fresh build directory or restore the original tools.")
    elif not configured:
        # Adopt an existing independently configured build only after checking actual executable identities.
        if not current["compiler"]["target"] or not current["compiler"]["stdlib"]:
            raise error("Cannot identify the compiler target/library for adoption.")
    with tempfile.NamedTemporaryFile(mode="w", dir=path.parent, delete=False, encoding="utf-8") as file:
        temporary = Path(file.name)
        file.write(encoded)
    try:
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)
