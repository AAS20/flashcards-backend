"""A separate CMake consumer adds and removes annotated controller modules."""
from pathlib import Path
import subprocess
import sys
import tempfile

root, cmake, compiler = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="flashcards-controllers-") as work:
    source = Path(work) / "source"
    controllers = source / "controllers"
    controllers.mkdir(parents=True)
    build = source / "build"
    (source / "CMakeLists.txt").write_text("""
cmake_minimum_required(VERSION 4.4.2)
project(HttpConsumer LANGUAGES CXX)
set(FLASHCARDS_BUILD_TESTS OFF)
add_subdirectory("${FLASHCARDS_SOURCE}/libs/reflection" reflection)
add_subdirectory("${FLASHCARDS_SOURCE}/libs/http" descriptors)
include("${FLASHCARDS_SOURCE}/cmake/DiscoverModules.cmake")
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE http::descriptors)
enable_cxx26(consumer PRIVATE)
cqrs_add_handler_scope(consumer controller_modules "${CMAKE_CURRENT_SOURCE_DIR}/controllers")
cqrs_enable_auto_discovery(TARGET consumer FILE_SETS controller_modules
    REGISTRY_MODULE fixture.imports)
""")
    main_file = source / "main.cpp"
    main_file.write_text("""
#include <cstdlib>
#include <meta>
#include <vector>
import http.descriptors;
import fixture.imports;
using Registry = http::Registry<^^fixture>;
static_assert(sizeof(Registry) > 0);
int main(int argc, char **argv) {
    return argc == 2 && Registry::size == static_cast<unsigned>(std::atoi(argv[1])) ? 0 : 1;
}
""")
    unchanged = main_file.read_bytes()

    def module(logical, op, path):
        return f"""module;
#include <expected>
export module {logical};
import http.descriptors;
export namespace fixture {{
[[= http::Route{{ http::Method::get, "{path}" }}, = http::OperationId{{ "{op}" }}, = http::Success<200, int>{{}}]]
std::expected<int, bool> {op}() {{ return 1; }}
}}
"""

    first = controllers / "first.cppm"
    second = controllers / "second.cppm"
    first.write_text(module("fixture.first", "first", "/first"))

    subprocess.run([cmake, "-S", str(source), "-B", str(build), "-G", "Ninja",
                    f"-DCMAKE_CXX_COMPILER={compiler}", f"-DFLASHCARDS_SOURCE={root}"], check=True)

    def run(count):
        subprocess.run([cmake, "--build", str(build), "--parallel", "2"], check=True)
        subprocess.run([str(build / "consumer"), str(count)], check=True)
        assert main_file.read_bytes() == unchanged

    run(1)
    second.write_text(module("fixture.second", "second", "/second"))
    run(2)
    second.write_text(module("fixture.renamed", "other", "/second"))
    run(2)
    second.write_text(module("fixture.renamed", "other", "/first"))
    collision = subprocess.run([cmake, "--build", str(build), "--parallel", "2"],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    assert collision.returncode and "http: duplicate method and route" in collision.stdout, collision.stdout
    second.unlink()
    run(1)
