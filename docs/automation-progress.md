# Flashcards C++26 automation v1.3: progress

Baseline: backend `ac4328d24d6898277b2a43b90da42b5404aac0a1`; frontend
`6261409a52974487ba8db4baa4371177054cf336`. The current checkout was clean
before work. The older archive named in the plan is not the checkout used.
The frontend, database migration and public OpenAPI artifact remain unchanged.

| ID | Status | Baseline SHA | Current revision | Files and evidence | Command / result | Remaining work |
|---|---|---|---|---|---|---|
| W00 / B00 | PARTIAL | ac4328d | ac4328d | `build/evidence/W00/b00-ac4328d/` | Release build and full CTest exit 0 (71/71); frontend build, lint and Vitest exit 0 (6/6); real HTTP integration and SQLite restart verified | Positive cross-module probe and 97-record differential comparison passed; broader corpus and performance baseline pending |
| W01 / F02 foundation | PASS | ac4328d | local automation branch | `libs/*/cmake/`, `tools/sync_build_support.py`, standalone source package CTests | Release build and full CTest exit 0 (75/75) | F01 and F03 are separate; W12 still owns final standalone distribution gates |
| W02 | PARTIAL | ac4328d | ad25355 | `build/evidence/W02/` | 81/81 and 97 identical differential records | Scaling, full differential corpus, extra fixtures |
| W02E | IMPLEMENTED | ac4328d | 4a8083e | `build/evidence/W02E/` | 92/92 and standalone AddressSanitizer (leak detection unavailable) | Additional scoped consumers in later stages |
| W03 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W03/` | 106 Release checks verified; 97 differential records equal; live UI passed | Full HTTP sanitizer matrix launched separately |
| W04 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W04/` | 117/117; HTTP/SQLite and frontend checks passed | Remaining controllers migrate in W07/W08 |
| W05 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W05/` | 135/135; exact HTTP/SQLite and CORS/frontend parity | Performance cost of owning DTOs to be measured at W12 |
| W06 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W06/` | 147/147 Release, baseline parity | W12 measures copy-on-move cost |
| W07 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W07/` | 175/175; all 14 descriptors and 8 path groups match | Live registry switch is W08 |
| W08 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W08/` | 182/182; 136 matching records; frontend/CORS | Extended sanitizer matrix in progress |
| W09 | IMPLEMENTED | ac4328d | local automation branch | `build/evidence/W09/` | 185/185, byte-identical public OpenAPI | — |
| W10–W13, including W11E/W11G | TODO | ac4328d | — | — | Not run | Continue from the prerequisites in the plan |

Toolchain used for baseline: GCC 16.2.1, CMake 4.5.1, Ninja 1.13.2,
Arch package snapshot 2026-11-27; Node.js 24.22.3 for frontend. The backend
was exercised through real HTTP by the frontend integration test, not a
manual browser session. The baseline CTest inventory and JUnit report are
kept separately from subsequent runs.

Unchanged file hashes:

- Migration: `18dbee82f0df8c2a6d2eb6c7a6899b292e135043311ecbc5e942fd516d2723e8`.
- OpenAPI: `5cea8a5d7c128a0c987861094f4c28271d1bdb3384112866bb1c7b45b58e9861`.

Second checkpoint: full Release CTest **76/76**; `./dev doctor` and
`./dev format --check` exited 0 with Clang 23.1.5. Formatting now uses an
atomic replacement after token validation. The differential harness matched
97 HTTP and SQLite records between the published baseline image for
`ac4328d` and the local executable. It reuses the four existing HTTP
scenarios; it does not yet cover the full §16.2 corpus.

## W02: initial shared reflection migration

The new std-only `reflection` module supplies canonical identities, exact and
template-family annotation lookup, accessible fields, concrete parameters and
bounded discovery. The real CQRS, serialization, validation and flashcard DTO
code uses these primitives; consumer-specific diagnostics and selection stay
local. The original CQRS presentation-based sort is intentionally unchanged
in this migration. Qualified signature keys are tested independently.

The standalone reflection suite (1 positive and 4 negative checks) passed.
The Release app built and the 97-record HTTP/SQLite differential comparison
passed against the published baseline. Unchanged migration and OpenAPI files
are both verified by hash. Remaining W02 details include the synthetic
scaling benchmark and broader bitfield, inaccessible and unnamed input
fixtures when their consuming plans are implemented.

Full Release CTest after the migration: **81/81**, including copied source,
offline FetchContent and installed consumers. Formatting and differential
checks passed. W02 is partial against the complete specification; the shared
module and its real consumers are ready. W02E typed errors is not implemented
yet. No GitHub writes and no frontend changes.

## W02E: typed-error foundation and Flashcards adoption

Standalone metadata/conversion and diagnostic checks passed **9/9**,
including seven intended compile failures. The two positive standalone
checks passed under AddressSanitizer with `ASAN_OPTIONS=detect_leaks=0`;
the unmodified sanitizer run reached LeakSanitizer, which could not
inspect the process in the isolated userspace. This is not a leak-check
pass. Release builds and the 97-record HTTP/SQLite differential comparison
passed for the real app. The frontend-to-API smoke test passed.

The six original domain error identities now have explicit metadata and
the application and transaction behavior share the typed storage boundary
converters. No HTTP presentation, native SQLite error format, validation
limits, retry policies or frontend files were changed. The runtime
diagnostic structures do not log automatically or expose raw exception
text. UE rows for deeper boundary, sender and workflow integration remain
deferred to the appropriate work packages.

Release CTest after W02E: **92/92**, including copied source, FetchContent
and installed package consumers; formatter check exit 0. Evidence:
`build/evidence/W02E/`. Next dependency: W03 independent CQRS request
inventory, inferred handlers and shared effective policy plan. The
commits are local only.

## W03 checkpoint A: independently discovered request registry

The production registry discovers command/query declarations separately from
their handlers. All 14 production functions use inferred Handler<> without
repeating the request type. The legacy Catalog facade shares RegistryCore.
A copied-module consumer and a positive automatic registry exercise static
dispatch; six new negative cases exercise eager diagnosis without send().
GCC Release passed 98/98. HTTP/SQLite matched all 97 existing differential
records. See `build/evidence/W03/discovery-ctest.log` and
`build/evidence/W03/discovery-differential/`. Shared configuration,
BehaviorFor, normalized policy ordering and further fixtures follow next;
this is not the final W03 gate.


## W03 checkpoint B: normalized policies and deterministic execution

The application declares its four shared policies once. All 14 handlers
still target their original functions and run the same four typed policy
values in the same order, verified by compile-time assertions. The same
resolved policy selection and topological order drive eager validation
and dispatch. Command/query markers replace the duplicated production
write flags. The module-discovery test now adds, renames and removes a
module that introduces a new request and handler; missing/unmarked cases
fail on registry instantiation. Legacy Catalog, typed handlers, subscriber
first failure, transactional retry and cache tests still run.

Release regression: 103 checks passed on the first run; three new
compile-negative fixtures failed due to an unqualified test-only type.
After qualifying that type, all three passed for their intended diagnostics.
Production binaries were unchanged by the fix. 97 differential records
matched and the frontend reached the rebuilt backend with working CORS.
ASan, UBSan and TSan passed the standalone CQRS check and all 21 core
application tests on a snapshot. ASan leak detection was disabled because
the isolated system does not allow LeakSanitizer to inspect the process.
The full HTTP sanitizer matrix was started separately. The ASan
configuration passed all 106 checks (without leak detection); UBSan
also passed all 106. The default TSan run passed 105/106; the live
HTTP case warned inside the Drogon/Trantor startup sequence in the
partially instrumented build. With both dependencies instrumented,
the real HTTP test passed without suppressions. The frozen W03 evidence
is under `build/evidence/W03/`.

The automatic inventory operates on concrete definitions: GCC 16.2.1
does not expose annotations on namespace template declarations through
`annotations_of`. Use a concrete annotated handler, or a supported class
with an explicit typed marker for overloaded call resolution. A workflow
factory resolver is not enabled by W03; it belongs to W11G.


## W04: explicit static reference injection

The independent injection module registers reference-producing accessors.
It does not scan context fields, construct services or keep a global
registry. It validates registrations eagerly, rejects temporary and
incompatible getter returns and preserves constness. Reference slots are
resolved once in function parameter order. A noncopyable tracked service
test verifies identity and that only the owner destroys the service.

All 14 production CQRS handlers now receive the existing Repository
reference directly. Transaction and other behaviors still run on the
existing Context, so handlers use the exact same transaction and instance.
The live /health controller receives Application& through the same
reference-binding library. Other controller binding migrates when the
HTTP descriptors are introduced. A multi-dependency CQRS test proves
ordered accessor evaluation, identity, const limits and error paths.
Legacy CQRS callers can still use Context& without an injection dependency.

Release 117/117, including isolated source-package coverage and eight
intended negative fixtures; formatter check clean. All 97 HTTP/SQLite
differential records matched the published baseline. The production
frontend-to-API smoke test and CORS preflight passed. No public API,
database migration, or frontend files changed.


## W05: target-driven object mapping

The independently buildable C++26 mapping library validates an explicit
target plan, independent of wire naming. It supports exact public paths,
nested objects, optional/sequence conversion, defaults and explicit
converters. It rejects unsupported pointer/reference/enum/narrowing and
lifetime conversions. Errors use their own stable typed domain and a
bounded collection with field/index paths; failed maps expose no
partial result.

Flashcards now projects Deck, Card, Review and Statistics into owning
output DTOs. Five DTO-to-request paths use the same library; routing
still supplies authoritative identifiers explicitly. ReviewOutcome's
201/200 logic and the fixed health response remain outside mapping.
Serialization annotations remain separate from mapping allowlists.
W12 retains the benchmark for the cost of the new owning strings.

Release 135/135, including the independent source package and 16 intended
compile failures. Formatter, live frontend/CORS, existing OpenAPI
consistency and all 97 baseline HTTP/SQLite records passed. No database
migration or frontend source changed.


## W06: shared validation plans and immutable values

The validation library expands RuleSet/Use in declaration order. It
rejects cycles and ambiguous/contradictory rule definitions; JSON Schema
hints read the same normalized rules without a dependency back from
serialization. Existing Unicode, UUID, ID, path-name and localized error
contracts remain in place.

Deck and card create/update operations now use distinct immutable
validated text types in their application handlers. Their mandatory
validation stage builds the typed pair once inside a per-dispatch scoped
slot. The handlers inject a reference to that validated slot and extract
the original scalar strings explicitly for the existing repository. The
raw public DTO and request shapes are unchanged. The opt-in JSON adapter
round-trips the underlying scalar and reuses the same SchemaHints; it
does not bypass validation for untrusted input. Copy-on-move preserves
the source invariant; its performance cost remains a W12 measurement.

Both checkpoints passed 147 Release tests. The final card-and-deck
candidate also matched all 97 checked baseline HTTP/SQLite records and
the real frontend API smoke test, including CORS. Formatter and OpenAPI
checks passed; SQL migrations and checked-in schema are unchanged.


## W07: reflected HTTP descriptors and shadow path groups

The independent descriptor module validates named paths, methods,
operation IDs, sources and types of parameters, response statuses,
adapter signatures and shared path group consistency. It imports
neither Drogon nor JSON. The new controller modules are discovered
from CMake's P1689 dependency scan without a central controller list.
A separate consumer verifies addition, removal, logical rename and an
eager collision diagnosis across modules.

All 14 production operation descriptions and eight grouped paths
matched the existing manifest, including methods, placeholder patterns,
editorial metadata, input source presence and response statuses.
The old live router still handles traffic at this checkpoint. Exact
live routing, typed invocations and the final transport-layer error
mapping are W08. The installed schema remains untouched.

175/175 Release checks passed, including 24 descriptor negatives,
standalone source package, the path grouping and controller manifest
shadow. Live legacy parity still matched all 97 checked HTTP/SQLite
records.


## W08: live HTTP registry, invocation frame and error projection

The server registers the eight reflected route groups at startup and
dispatches all 14 production operations through them. The old manual
registration inventory has been removed. The existing Drogon request
wrapper still owns path parsing, Allow, HEAD/OPTIONS, CORS/PNA, safe
logging and response decoration. Typed synchronous invocation owns the
actual value slots and borrows only from the scoped decoded request and
the application instance. The current Flashcards adapter permits up to
one Id path parameter and its existing string query/body shapes; the
independent descriptor layer also understands header, cookie and optional
metadata without claiming generic runtime support yet.

Transport binding issues are separate from typed domain errors. A
compile-time error map covers all six real values and rejects duplicate,
missing, aliased or inconsistent entries. Only invalid input keeps
field details. Unknown codes and sanitized server errors keep fixed
public text. 204 responses and existing 200/201 review behavior stay
unchanged.

182/182 Release checks passed. The differential corpus now also covers
path-before-body precedence, malformed/duplicate JSON, URI/query edge
cases, HEAD, CORS/PNA and log/request-ID correlation. All 136 compared
HTTP/SQLite records match the published baseline. Frontend API smoke
and formatter passed. Full ASan, UBSan and uniformly instrumented TSan
were started from a frozen source snapshot. The full ASan pass
finished 182/182 without leak detection. The other results are tracked
separately.


## W09: OpenAPI from the live controller registry

The offline generator uses the exact compiled registry that drives
the server. Explicit names on referenced DTOs form the component
worklist; the catalog deduplicates identity/direction and rejects a
conflicting name or an unresolved reference. Shared component refs
must match the controller's actual payload schema. Author-written
prose and examples stay next to the described controller or in shared
document metadata. The 14-operation JSON manifest was removed.

Two executions and a separate source build produced the same bytes
as the original published `docs/site/openapi.yaml`:
`5cea8a5d7c128a0c987861094f4c28271d1bdb3384112866bb1c7b45b58e9861`.
Changing only an annotation in the separate build changed exactly the
same field in the registry view and generated document. The vendored
official v3.1 schema validated the document, nine examples and three
negative instances offline; 116 real HTTP response bodies or empty
responses were checked against generated metadata.

185/185 Release tests, exact 136-record differential, live frontend
smoke and formatting all passed. The Docker build input reference
was updated; no container publication or GitHub push was performed.

## W10: SQLite value mapping and bind plans

The independent `sqlite_mapping` C++26 module uses SQLite's C API and
shared reflection/errors. It validates the parameter shape before any
bind, checks storage classes before conversion, produces owning rows,
and reports shape, range, conversion and cardinality failures separately.
The application's repository uses it for the real deck, card, review and
statistics paths. Deck insertion uses named parameters; other statements
still use checked positional parameters.

All 14 handwritten statements were compared. Twelve remain identical;
the other two only add named bind labels or output aliases. The existing
connection and transaction owner, migration SHA and published OpenAPI
SHA remain unchanged. The 136-record HTTP/SQLite differential, standalone
package, storage cases, literal UTF-8 bind and frontend smoke passed.
Evidence includes the full Release test run and a separate OpenAPI
mutation retry because its concurrent nested build hit the 240-second
limit. Sanitized snapshots run separately.

## W11: deterministic generated boundary tests

The test-only generator derives one-field mutations from compiled
OpenAPI metadata and explicit fixture adapters. It exercises deck, card,
and review input and the study query against the real HTTP app and a
disposable SQLite database. Covered cases include text code-point limits,
adjacent boundaries, malformed UTF-8/NUL, defaults, required fields,
scalar kinds, invalid UUID, integer overflow and enum spelling.
Independent fixtures assert expected outcomes, interaction precedence
and that a deliberately wrong status and a deliberately wrong normalized
value both fail. Duplicate IDs and excess cases are errors.

Two executions produce 66 generated cases and identical JSON bytes
(SHA-256 `42a569f92232e997efb79fb6f075d60282a6dd5cca60579d218b9db824dec358`).
This is one CTest test with two Python methods, not 66 CTest tests.
Existing handwritten cases and independent compile-negative and SQLite
fixture families stay enabled. Custom validation and other shapes
without fixtures do not silently acquire a generated oracle.

## W11E: opt-in real sender execution

Default CQRS and HTTP remain independent of a provider. The optional
execution module selects and probes the real pinned NVIDIA stdexec
provider in GCC 16.2.1; the standard header's native probe fails.
The owned scheduled adapter preserves complete synchronous pipeline and
commit semantics. A reflected native handler composes a delayed child
with typed policy adapters; business errors, infrastructure failure
and stop remain distinct. Serial notifications retain registry order;
explicitly independent parallel subscribers use a separate context and
retain registry-order business error selection. Bounded native retries
use fresh attempts and the provider trampoline.

Verified targeted Release (13/13, including eight native compile
negatives), the real disposable SQLite late-stop example, three
independent package consumer modes and fifty queued-cancel and
notification barrier iterations. The full enabled Release and
separate sanitizer jobs are recorded independently. See EX acceptance
rows for the outstanding environment and lifecycle edge cases.

## Состояние после расширения графов и упаковки

Отдельные журналы отражают разные ревизии, а не один «финальный»
билд. На a21b4f4 прошёл полный combined Release: 302/302, включая
191 отрицательную компиляцию. Затем локально проверены точная граница
invoke, эффекты графа, реальный SQLite late stop и явное участие,
нативные terminal-каналы, независимые пакеты и тесты CLI. Ничего
не публиковалось; публичная спецификация и исходный frontend неизменны.

Текущая верхнеуровневая точка входа для разработчика:
[порядок чтения](source-navigation.md) · [API](public-api-map.ru.md) ·
[решения](automation-decisions.md). Ревизии, последние команды,
проверяемые данные и открытые ограничения:
[контрольная точка](execution-checkpoint.md) и
[матрица v1.3](automation-acceptance.ru.md).
