"""Measure standalone C++26 reflected fields without touching a production entity."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
COUNTS = (14, 100, 500)
MEASURE = """
import json, resource, subprocess, sys, time
start = time.perf_counter()
with open(sys.argv[1], "w") as log:
    status = subprocess.run(sys.argv[2:], stdout=log, stderr=subprocess.STDOUT, timeout=180).returncode
usage = resource.getrusage(resource.RUSAGE_CHILDREN)
print(json.dumps({"seconds": round(time.perf_counter() - start, 4), "exit_code": status,
                  "max_rss_kib": usage.ru_maxrss, "cpu_user_seconds": round(usage.ru_utime, 4)}))
"""


def fixture(count):
    fields = "\n".join(f"    [[= Position{{ {index} }}]] int field{index};" for index in range(count))
    return f"""#include <meta>
#include <cstddef>
import reflection;
struct Position {{ std::size_t n; }};
struct Fields {{
{fields}
}};
consteval bool check() {{
    const auto fields = reflection::publicFields<Fields>();
    if (fields.size() != {count}) return false;
    std::size_t position = 0;
    for (auto field : fields) {{
        if (!std::meta::has_identifier(field)) return false;
        const auto mark = reflection::uniqueAnnotation<Position>(field);
        if (std::meta::extract<Position>(mark).n != position++) return false;
    }}
    return reflection::findField<Fields>("field{count - 1}") == fields.back();
}}
static_assert(check());
int main() {{ return 0; }}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--cmake", default="cmake")
    parser.add_argument("--compiler", default="g++")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory(prefix="flashcards-reflection-scale-") as directory:
        root = Path(directory)
        shutil.copytree(ROOT / "libs/reflection", root / "reflection")
        (root / "CMakeLists.txt").write_text("""cmake_minimum_required(VERSION 4.4.2)
project(Scale LANGUAGES CXX)
add_subdirectory(reflection)
add_executable(scale main.cpp)
target_link_libraries(scale PRIVATE reflection::reflection)
target_compile_features(scale PRIVATE cxx_std_26)
target_compile_options(scale PRIVATE -ftime-report)
""")
        (root / "main.cpp").write_text("int main() {}\n")
        build = root / "build"
        subprocess.run([args.cmake, "-S", root, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
                        f"-DCMAKE_CXX_COMPILER={args.compiler}"], check=True)
        subprocess.run([args.cmake, "--build", build, "--target", "scale", "--parallel", "1"], check=True)
        for count in COUNTS:
            (root / "main.cpp").write_text(fixture(count))
            log = args.output / f"fields-{count}.log"
            command = [sys.executable, "-c", MEASURE, str(log), args.cmake, "--build", str(build),
                       "--target", "scale", "--parallel", "1"]
            report = json.loads(subprocess.check_output(command, text=True))
            report.update(fields=count, profile=log.name)
            results.append(report)
            (args.output / "report.json").write_text(json.dumps(results, indent=2) + "\n")
            if report["exit_code"]:
                raise SystemExit(f"Reflection scale {count} failed; see {log}")
            subprocess.run([build / "scale"], check=True)
            print(f"{count} fields: {report['seconds']} s; {report['max_rss_kib']} KiB maximum child RSS")


if __name__ == "__main__":
    main()
