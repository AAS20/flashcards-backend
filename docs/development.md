# Flashcards development

GCC 16.2.1 or newer, its matching libstdc++, CMake and CTest 4.4.2 or newer,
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
settings. Without overrides, the CLI and CMake presets use the same paths.

### Reuse the local build cache

Run `build` again, not `rebuild` or `clean`. Ninja keeps object files, module
interfaces (BMIs), and timestamps together; the same preset and cache slot
reuse them on the next invocation. To keep two toolchains side by side:

```bash
export CMAKE=/path/to/cmake-4.4.2/bin/cmake
export CTEST=/path/to/cmake-4.4.2/bin/ctest
export FLASHCARDS_CACHE_SLOT=gcc16-cmake442
./dev --preset release --jobs 4 build
./dev --preset release --jobs 4 build
```

This optional slot is for `./dev`; the native CMake preset still uses
`build/release`. The slot lives under `build/cache/gcc16-cmake442/release`.
Keep it at the same path with the same compiler, configuration and checkout.
Use a different slot when switching toolchains. Cache slots have independent
locks and compiler fingerprints. Do not copy GCC BMIs between toolchains
or turn on ccache's module sloppiness: [ccache does not support standard named C++ modules](https://ccache.dev/manual/latest.html#_c_modules).

| Command | Action |
| --- | --- |
| `configure`, `build`, `rebuild`, `clean` | Configure or build a preset. `clean` uses the configured Ninja clean target. |
| `test` | Prepare test targets. On CTest 4.5+ rerun existing failures and select out-of-date tests; 4.4.2 runs the selected tests without skipping. |
| `test --full`, `--failed`, `--list`, `--resume` | Full, failed, inventory or CTest checkpoint mode. |
| `test --suite LABEL`, `--name REGEX`, `--repeat N` | Select labeled and named tests or repeat to detect flakiness. |
| `test --prepare-only --suite LABEL` | Build only the selected test dependencies, without running tests. |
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
may select zero tests after an earlier full run on CTest 4.5+. On CTest
4.4.2 ordinary unfiltered `test` runs the full inventory; `--suite` and
`--name` still prepare and run just the requested tests and fixtures.
For installation, CMake 4.4.2 builds the runtime server (runtime component)
or the default build before staging, instead of using `install_prep`.

## Where to change CMake

The root `CMakeLists.txt` describes build options, targets, dependencies and
install rules. Test registration is organized by purpose under
`cmake/testing/`: core checks, standalone source packages, optional Workflow
oracles, package consumers and HTTP integration. Test definitions stay in the
root CMake directory scope so their existing dependencies and paths resolve
on CMake 4.4.2. One oracle loop creates sync and sender variants.

`cmake/Cxx26.cmake` defines the GCC/module/contract and sanitizer settings.
After changing a shared helper, run `python3 tools/sync_build_support.py` to
refresh the standalone library copies, then the same command with `--check`.
The copies make each source package usable without the backend checkout.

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
archive builds with the same presets. `scripts/smoke_image.sh` verifies
startup and persistence in an isolated volume.

Docker's BuildKit builder keeps package downloads and build layers locally.
To keep an explicit layer cache on disk, including across builder instances,
pass the same directory to each build (choose a separate directory for each
platform and avoid concurrent writes to it):

```bash
./dev docker build --cache-dir build/docker-cache
./dev docker build --cache-dir build/docker-cache
```

The cache is excluded from the build context. BuildKit's local cache grows
over time; see the [local cache backend](https://docs.docker.com/build/cache/backends/local/).
The GitHub workflow imports and exports BuildKit layers through the
[GitHub Actions cache](https://docs.docker.com/build/cache/backends/gha/),
but reruns the unit tests rather than reusing their results. It builds the
`ci-unit` profile, without the HTTP server and Drogon, and publishes only test
reports as workflow artifacts. It does not publish an image or deploy Pages.
The local `checks` Docker target still runs the full suite, and the CLI's
sanitizer commands are unchanged.

```bash
# Reuse layers in the same Buildx builder; rerun only the unit-test stage.
docker buildx build --target unit-evidence --no-cache-filter unit-checks   --output type=local,dest=ci-evidence .
# The same selection outside Docker:
./dev --preset ci-unit --jobs 4 test --suite '^unit$'
```

## Локальная приёмка и изолированные режимы

```sh
./dev acceptance --dry-run
./dev acceptance --quick
./dev acceptance --baseline-server /path/to/old-server \
    --baseline-migrations /path/to/old-migrations \
    --execution-source /path/to/pinned-stdexec --frontend ../flashcards-frontend
./dev --preset release test --list --suite generated
./dev --preset release test --name '^http-api$'
./dev --preset workflow-sync test --suite workflow
./dev --preset workflow-execution build -D CQRS_STDEXEC_SOURCE_DIR=/path/to/pinned-stdexec
```

Приёмка не публикует код или контейнеры. У каждого прогона отдельные
`report.json` и `summary.md` в `build/evidence/acceptance/`. Быстрый
режим всегда отмечен как частичный. Проверки с меткой
`external-consumer` уже входят в полный прогон Release. Этап
`independent-consumers` подтверждает их по свежим копиям инвентаря
и JUnit этого же прогона и сохраняет `independent-consumers.json`,
не пересобирая и не запуская проверки повторно. В изолированной копии
отдельного пакета собирается только исполняемый тест, который там
запускается; полный набор тестов библиотек по-прежнему входит
в общий прогон. Недоступные входы явно блокируют
свои шаги. `--allow-partial` допускает отсутствие внешнего инструмента,
но не скрывает реальное падение: при FAIL код завершения всегда ненулевой.
Официальная схема проверяется явно, даже если локальный CTest не
зарегистрировал этот тест. Для отдельного Python с установленными
`jsonschema` и `referencing` укажите `--schema-python /путь/к/python`.
Полная команда дополнительно сверяет реальные ответы из differential
с этой же схемой и записывает отдельные результаты. Полный прогон не
подменяется инкрементальным. Python-команды безопасной распаковки
используют `tarfile` с фильтром данных (Python 3.12 или обновлённый backend).

Подготовка выборочных тестов использует реальные цели Ninja
`test_prep/<имя>`. Для GoogleTest сначала собирается только бинарник,
позволяющий CTest обнаружить динамические имена. Полный прогон
собирает этот bootstrap и `test_prep/all`. Отчёты выбранных тестов и
повторов не перезаписывают итоговый JUnit. Сборка хранит отпечаток
компилятора, CMake, CTest, Ninja, флагов и поставщика исполнения; смена
инструментария требует отдельного каталога. Одновременный запуск для
одной конфигурации отклоняется без остановки текущего процесса.

На GCC один тест `workflow-async-registered` использует генерацию кода
как в Release даже в Debug: развёртывание вложенных sender-проверок
поставщика может исчерпать память компилятора. У самого теста остаются
явные проверки результата, отмены и жизненного цикла; опции санитайзеров
не снимаются. На остальные тесты, сервер и библиотеки настройка не влияет.

Для сравнения чистой и инкрементальной сборки:
`./dev benchmark --baseline ac4328d --samples 3 --jobs 3`.
Изменения компиляционной зависимости имитируются только во временных
копиях. Ничего из этой проверки не публикуется.

Поддержка CLion: внешний CMake 4.4.2 или новее и GCC 16.2.1, генератор Ninja, отдельный
профиль сборки. Если IDE не поддерживает декларацию модулей, запустите
`./dev ide --preset release` и используйте фактический compile database
и внешний build target; это не подтверждает полноту подсветки в IDE.
Проверено: dry-run CLI выбирает цель `flashcards-server`, а существующий
Release-каталог действительно содержит исполняемый сервер и
`compile_commands.json` с 345 записями, включая флаги reflection,
contracts и modules для модуля приложения. В этой среде GDB
недоступен, графическая отладка и запуск из CLion не проверялись.

Граф встроенного read-only примера можно вывести без запуска БД:
`./dev workflow list` и
`./dev workflow graph deck-details --format mermaid --output deck-details.mmd`.


Практические примеры: [X01–X32](consumer-scenarios.ru.md),
[workflow sync и sender](workflows.md), [путь CreateDeck до SQLite](create-deck-walkthrough.ru.md).
[Количество ручных регистраций и строк кода](automation-source-delta.ru.md)
приведено отдельно от [времени сборки](automation-build-performance.md).

### Проверка Doxygen

`./dev docs` создаёт `build/documentation/html/index.html`. Нужен Doxygen
в PATH или указанный переменной `DOXYGEN`. Сборка выполнялась Doxygen
1.18.0. Справочник проверяет локальные переходы между страницами и
файлами; ссылки из примеров ведут к экранированному HTML с исходниками.
C++26-атрибут на `flashcards::ErrorCode` этот Doxygen не разбирает:
объявление остаётся в [исходнике](../src/domain.cppm), но не индексируется
отдельным перечислением. Компилятор проверяет его независимо от Doxygen.
