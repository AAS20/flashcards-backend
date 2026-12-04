# Backend module boundaries

| Module | Role |
| --- | --- |
| cqrs | Handler, subscriber and policy annotations, reflected registry and static pipelines |
| validation | Unicode inspection, field and object rules and structured violations |
| serialization | JsonCpp mapping, representation metadata, codecs and schema generation |
| flashcards.domain | Domain types and invariants |
| flashcards.application.requests | Commands, queries, shared rule metadata and repository ports |
| flashcards.application.behaviors | Logging, timing, validation and SQLite adapters |
| flashcards.handlers.decks, cards, study | Business handlers in separate discovery modules |
| flashcards.application.discovery | Generated aggregate imports from GCC P1689 scan results |
| flashcards.application.registry | Known catalog and namespace discovery roots |
| flashcards.application | Caller-facing mediator façade and error boundary |
| flashcards.infrastructure.sqlite | Existing SQL, migrations and RAII transactions |
| flashcards.presentation.dto | Allowlisted wire types, record views and schema hints |
| flashcards.presentation.http | Drogon routing, request parser and HTTP status/error mapping |
| flashcards.contracts | Application contract-violation diagnostics |

HTTP retains strict JsonCpp parser settings and builds a typed input DTO.
The application maps the DTO to a request. Its reflected pipeline logs and
measures the request, validates it, and opens the existing SQLite
transaction. A success commits before HTTP serialization. A recoverable
failure unwinds and maps to the original error format. Read transactions
retain snapshot consistency. Write transactions serialize revision and UUID
checks. The repository owners and migration are unchanged.

The OpenAPI tool derives operations from the same reflected registry that
routes live HTTP requests. It combines generated component schemas with
document-level metadata in `docs/openapi-info.json`. The static artifact is
JSON formatted as YAML for Swagger UI. CTest checks deterministic output,
references and wire semantics.

GCC 16.2.1 synthesizes the contract violation type in a TU using a native
check. Importing the diagnostics module into such a TU caused a conflict
at that synthesized type and then a gimplification ICE after adding the
header. The checked TU links to the global ABI symbol without importing
its module. The startup TU imports the diagnostics module and separate
termination tests verify custom diagnostics for native preconditions,
postconditions and assertions.

## Stabilized module structure

```mermaid
flowchart LR
    HTTP["HTTP routes and CORS"] --> Codec["JSON request and response codec"]
    HTTP --> Application["Application::send"]
    Codec --> JSON["serialization"]
    Codegen["OpenAPI generator"] --> JSON
    Application --> Registry["Eager CQRS registry"]
    Registry --> Imported["File-set-generated imports"]
    Imported --> Handlers["Deck, card and study handlers"]
    Registry --> Policies["Validation, measurement, transaction"]
    Policies --> Validation["validation"]
    Handlers --> Store["SQLite repository"]
    Store --> Connection["Connection, migration and transaction"]
    Store --> Statement["Prepared statement adapter"]
```

Start in `src/api.cpp` to find a route, `src/http/codec.cppm` for DTO
conversion, `src/application.cppm` for dispatch, and `src/handlers/`
for the business operation. The SQL for the operation is in
`src/storage/decks.cpp`, `src/storage/cards.cpp` or `src/storage/reviews.cpp`.
Connection setup and transaction ownership are in
`src/storage/connection.cpp`. Validation error paths and wire DTO keys
are independently specified with `validation::PathName` and `json::Name`.

| Library | Source-reading order |
| --- | --- |
| CQRS | `cqrs.cppm` for the mediator facade, `policies.cppm` for annotation contracts, `registry.cppm` for eager checks, `reflection.cppm` for discovery and invocation, `ordering.cppm` for constraints, `cache.cppm` for cache synchronization. |
| Serialization | `serialization.cppm` for the public partitions, `metadata.cppm` for descriptors and eligibility, `encoding.cppm` and `decoding.cppm` for conversion, `schema.cppm` for the direction-specific schema. |
| Validation | `validation.cppm` for the public partitions, `text.cppm` for UTF-8 and rule declarations, `rules.cppm` for field paths, rule selection and object traversal. |

Pipeline priority order is checked before dispatch. Retry classifies errors,
counts total attempts, and refuses an uncertain commit. A transaction
behavior used with retries must complete rollback before another attempt can
start. Flashcards does not register retry or cache policies in production.

The cache's global epoch prevents a computation crossing invalidation from
publishing stale data. Consumers own invalidation after commit and enforce
ambient transaction restrictions. The interval between commit and
invalidation is observable by readers.

JSON Schema captures structural validation and wire types. Text input is
normalized and measured by Unicode code points at runtime. JSON Schema
cannot express trimming before measuring or all application whitespace rules.
The schema uses `x-normalizedMaxLength` to describe normalization-sensitive
limits. Run `tests/verify_schema_examples.py` with Python jsonschema, the
server path and migration directory to compare real examples with the
generated schemas.

## Опциональные расширения CQRS

Зависимость направлена от `cqrs_execution` к `cqrs`, а не наоборот.
Провайдер выбирается только включённой конфигурацией. Отдельная
`cqrs_workflow` использует общую регистрацию и статический план
политик без провайдера. `cqrs_workflow_execution` зависит от обоих
опциональных интерфейсов, но не используется сервером по умолчанию.
См. [маршрут чтения исходников](source-navigation.md) и README пакетов.
