"""Check the exact layout and that repeated formatting keeps it stable."""
import difflib
from pathlib import Path
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from vertical_format import format_cpp


def main(formatter, clang):
    fixtures = sorted((ROOT / "tests" / "format-golden").glob("*.input"))
    if not fixtures:
        raise RuntimeError("No formatter fixtures found")
    success = True
    with tempfile.TemporaryDirectory(prefix="flashcards-format-") as directory:
        work = Path(directory)
        shutil.copyfile(ROOT / ".clang-format", work / ".clang-format")
        for fixture in fixtures:
            source = work / f"{fixture.stem}.cpp"
            source.write_bytes(fixture.read_bytes())
            expected_path = fixture.with_suffix(".expected")
            expected = expected_path.read_bytes()
            for attempt in ("first", "second"):
                actual = format_cpp(source, formatter, clang)
                source.write_bytes(actual)
                if actual != expected:
                    print("".join(difflib.unified_diff(
                        expected.decode().splitlines(keepends=True), actual.decode().splitlines(keepends=True),
                        fromfile=expected_path.name, tofile=f"{fixture.name} ({attempt} pass)",
                    )), end="", file=sys.stderr)
                    success = False
        source = work / "unsafe.cpp"
        original = b"int guarded() { return 7; }\n"
        source.write_bytes(original)
        unsafe_formatter = work / "unsafe-formatter"
        unsafe_formatter.write_text("#!/bin/sh\nprintf '%s\\n' 'int guarded() { return 8; }'\n")
        unsafe_formatter.chmod(0o700)
        try:
            format_cpp(source, str(unsafe_formatter), clang)
        except ValueError as error:
            if "changed tokens" not in str(error) or source.read_bytes() != original:
                raise
        else:
            raise RuntimeError("The formatter accepted a change to the original tokens.")
        # In a raw literal, whitespace is application data, not a layout gap.
        raw = b'const char *sql = R"q(SELECT  1)q";\n'
        source.write_bytes(raw)
        unsafe_formatter.write_text("#!/bin/sh\nsed 's/SELECT  1/SELECT 1/' \"$1\"\n")
        try:
            format_cpp(source, str(unsafe_formatter), clang)
        except ValueError as error:
            if "changed tokens" not in str(error) or source.read_bytes() != raw:
                raise
        else:
            raise RuntimeError("The formatter accepted a change inside a raw literal.")
    return 0 if success else 1


if __name__ == "__main__":
    raise SystemExit(main(*sys.argv[1:]))
