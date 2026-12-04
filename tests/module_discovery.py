"""Build a separate consumer and verify that handler module changes need no registry edits."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(sys.argv[1]).resolve()
cmake, compiler = sys.argv[2:]

with tempfile.TemporaryDirectory(prefix="flashcards-module-discovery-") as work:
    source = Path(work) / "source"
    build = source / "build"
    scope = source / "handlers"
    scope.mkdir(parents=True)

    (source / "CMakeLists.txt").write_text("""
cmake_minimum_required(VERSION 4.4.2)
project(DiscoveryExample LANGUAGES CXX)
set(FLASHCARDS_BUILD_TESTS OFF)
add_subdirectory("${FLASHCARDS_SOURCE}/libs/reflection" reflection)
add_subdirectory("${FLASHCARDS_SOURCE}/libs/cqrs" cqrs)
include("${FLASHCARDS_SOURCE}/cmake/DiscoverModules.cmake")
add_executable(example main.cpp)
enable_cxx26(example PRIVATE)
target_link_libraries(example PRIVATE cqrs::cqrs)
target_sources(example PUBLIC FILE_SET CXX_MODULES FILES types.cppm)
cqrs_add_handler_scope(example handler_modules "${CMAKE_CURRENT_SOURCE_DIR}/handlers")
cqrs_enable_auto_discovery(TARGET example FILE_SETS handler_modules handler_modules
    REGISTRY_MODULE fixture.imports)
""")
    (source / "types.cppm").write_text("""
module;
#include <expected>
export module fixture.types;
import cqrs;
export namespace shape {
struct [[=cqrs::Query{}]] Read { using result_type = std::expected<int, bool>; };
struct [[=cqrs::Command{}]] Write { using result_type = std::expected<int, bool>; };
struct Context {};
}
""")
    (source / "main.cpp").write_text("""
#include <meta>
#include <expected>
import cqrs;
import fixture.types;
import fixture.imports;
int main() {
  shape::Context context;
  using Config = cqrs::Configuration<shape::Context, cqrs::Discovery<^^shape, ^^actions>>;
  cqrs::AutoMediator<Config> mediator(context);
  return mediator.send(shape::Read{}) == 1 && mediator.send(shape::Write{}) == 2 ? 0 : 1;
}
""")
    registry = (source / "main.cpp").read_bytes()
    write = "[[=cqrs::Handler<>{}]] shape::Write::result_type write(const shape::Write&) { return 2; }"
    read = "[[=cqrs::Handler<>{}]] shape::Read::result_type read(const shape::Read&) { return 1; }"

    def module(name, body):
        return f"""export module {name};
import cqrs;
import fixture.types;
export namespace actions {{ {body} }}
"""

    primary = scope / "primary.cppm"
    primary.write_text(module("fixture.primary", read + "\n" + write))
    subprocess.run([cmake, "-S", source, "-B", build, "-G", "Ninja", f"-DCMAKE_CXX_COMPILER={compiler}",
                    f"-DFLASHCARDS_SOURCE={root}"], check=True)

    def run(imports):
        subprocess.run([cmake, "--build", build, "--parallel", "2"], check=True)
        subprocess.run([build / "example"], check=True)
        generated = build / "fixture.imports.cppm"
        found = [line[14:-1] for line in generated.read_text().splitlines() if line.startswith("export import ")]
        assert found == sorted(imports), found
        assert (source / "main.cpp").read_bytes() == registry

    run(["fixture.primary"])
    imports_file = build / "fixture.imports.cppm"
    timestamp = imports_file.stat().st_mtime_ns
    run(["fixture.primary"])
    assert imports_file.stat().st_mtime_ns == timestamp

    secondary = scope / "second.cppm"
    primary.write_text(module("fixture.primary", read))
    new_message = "struct [[=cqrs::Query{}]] New { using result_type = shape::Read::result_type; };"
    new_handler = "[[=cqrs::Handler<New>{}]] New::result_type newlyAdded(const New&) { return 3; }"
    secondary.write_text(module("fixture.second", "\n".join((write, new_message, new_handler))))
    run(["fixture.primary", "fixture.second"])
    secondary.write_text(module("fixture.renamed", "\n".join((write, new_message, new_handler))))
    run(["fixture.primary", "fixture.renamed"])
    def fails_as(body, diagnostic):
        secondary.write_text(module("fixture.renamed", body))
        failure = subprocess.run([cmake, "--build", build, "--parallel", "2"],
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        assert failure.returncode != 0 and diagnostic in failure.stdout, failure.stdout
        assert (source / "main.cpp").read_bytes() == registry

    fails_as(write + "\n" + new_message, "cqrs: missing handler")
    fails_as("\n".join((write, new_message.replace("[[=cqrs::Query{}]]", ""), new_handler)),
             "cqrs: handler for an unknown catalog request")

    secondary.unlink()
    primary.write_text(module("fixture.primary", read + "\n" + write))
    run(["fixture.primary"])
