# Flashcards development

GCC 16.2.1 or newer, its matching libstdc++, CMake and CTest 4.5 or newer,
Ninja 1.11 or newer, Git, Python 3.10 or newer, SQLite, JsonCpp and GoogleTest
are used by the backend. The HTTP target uses Drogon 1.9.14, OpenSSL, zlib and
libuuid. Configure with `-D CMAKE_PREFIX_PATH=/path/to/prefix` when using a
separate dependency prefix. Otherwise CMake obtains the pinned Drogon source.

```bash
./dev doctor
./dev configure --preset debug
./dev build --preset debug --jobs 6
./dev test --suite cqrs
./dev test --full
FLASHCARDS_PORT=8081 ./dev run
```

The CLI accepts `CMAKE`, `CTEST`, `CC`, `CXX`, `NINJA`, `GDB`,
`CLANG`, `CLANG_FORMAT`, `CLANG_TIDY`, `DOXYGEN` and `DOCKER` executable
overrides. It passes argument vectors to tools and propagates failures. The
presets use separate `build/<preset>` directories and export compilation
databases. An ignored `CMakeUserPresets.json` can define local native CMake
settings. CLI presets keep their canonical binary directories so run, test,
and install resolve the same artifacts.

| Command | Action |
| --- | --- |
| `configure`, `build`, `rebuild`, `clean` | Configure or build a preset. `clean` uses the configured Ninja clean target. |
| `test` | Build `test_prep/all`, then select out-of-date tests. Existing failures are rerun before incremental selection. |
| `test --full`, `--failed`, `--list`, `--resume` | Full, failed, inventory or CTest checkpoint mode. |
| `test --suite LABEL`, `--name REGEX`, `--repeat N` | Select labeled and named tests or repeat to detect flakiness. |
| `run`, `debug` | Start the server, including under GDB. Use `--` to forward executable arguments. |
| `ide` | Build the backend and print the compilation database and executable paths. |
| `openapi` | Generate deterministic `openapi.yaml` under the selected build directory. |
| `sanitize asan\|ubsan\|tsan` | Use an isolated sanitizer preset and execute its suite. |
| `install --component runtime\|development` | Build installation dependencies and stage the component. |
| `package` | Create a deterministic source archive from the committed tree. |
| `docker build\|run\|test\|stop` | Manage a local development image and labeled development container. |
| `benchmark` | Measure clean and no-change builds using the chosen toolchain and parallelism. |
| `format --check`, `format --changed` | Verify or apply the Vertical Allman formatter. |
| `lint`, `lint --changed`, `lint --suite cqrs` | Run clang-tidy using the actual compilation database. |
| `lint --engine gcc --suite backend` | Analyze backend implementation files using GCC and their module mappers. |
| `metrics`, `quality` | Print approximate source metrics or run the formatter check and GCC analysis. |
| `docs`, `acceptance` | Run Doxygen where installed or execute full local CTest, OpenAPI and supported quality checks. |

The unfiltered full test writes `Testing/results.xml` and `Testing/inventory.json`.
Incremental and filtered runs use separate report names so an empty selection
does not replace the last full result.
The compile-negative cases require the expected diagnostic. Labels identify
unit, HTTP, integration, concurrency, contracts, compile-negative, discovery,
schema, external consumers and quality checks. A no-change incremental run
may select zero tests after an earlier full run.

## Editing and debugging

In CLion, use a system toolchain pointing to the chosen GCC, CMake, Ninja
and GDB. Open this directory as a CMake project and select the Debug preset.
Create a CMake Application run/debug configuration for `flashcards-server`.
Set the working directory and the same `FLASHCARDS_*` environment used by the
terminal command.

For compilation database mode, run `./dev ide --preset debug` and open the
printed `compile_commands.json`. Set a custom build command to
`./dev build --preset debug` and the executable to the printed binary.
The database collects the actual GCC reflection, contract and module
options. Clang-based IDE indexing may flag GCC-specific syntax and cannot
consume GCC BMI files. The terminal GDB workflow remains available.
The CLion GUI run and debug workflow requires a separate IDE check.

To use CMake instrumentation, configure with
`-D FLASHCARDS_INSTRUMENTATION=ON`. Timing records stay under
`build/<preset>/.cmake/instrumentation`. A major partition topology change
may require `./dev rebuild` if GCC reports an old BMI CRC or import
dependency mismatch.

## Static analysis

Clang 23's raw lexer supports token-preserving layout verification.
Clang-tidy 23 cannot consume GCC flags such as `-fcontracts`,
`-fmodule-mapper`, and `-fdeps-format=p1689r5`, or read the resulting GCC
BMIs. `./dev lint` reports compiler failures. The GCC quality check compiles
backend implementation files with `-fanalyzer` and the actual build preset
module inputs. It writes scratch object output to a temporary directory.
GCC compilation and tests cover the interfaces and templates exercised by
their normal consumers.

## Distribution

`./dev install --component development` installs package metadata,
archives and module source interfaces for `cqrs::cqrs`,
`serialization::serialization`, and `validation::validation`.
The package version is 0.2.0. The CMake SemanticVersion policy maintains
same-minor compatibility before 1.0. Use the same compiler and ABI for the
static archives. The receiving build compiles its own BMIs.

`./dev package` archives tracked sources under a single directory and
validates required entries and artifact exclusions. An unpacked source
archive builds with the same presets. The Docker checks target uses the CI
preset and exports JUnit and an inventory. `scripts/smoke_image.sh` verifies
startup and persistence in an isolated volume.
