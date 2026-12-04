# Практические сценарии X01–X32

Статус ниже относится к перечисленным проверкам, не ко всем требованиям сценария. Источники: JUnit и завершённые строки CTest. Нет результата = нет подтверждения.
Сначала настройте соответствующий preset; для sender передайте явный путь к stdexec.
Повтор: `./dev --preset <preset> test --name '^(имя1|имя2)$'`.
Точные имена и ограничения приведены ниже. Разные SHA не подменяют финальную приёмку.

## X01. Минимальный standalone CQRS: команда без базы данных (W03)

**PASS** · CQ01,CQ02,PKG07 · `release`.
Пример: [`libs/cqrs/examples/minimal.cpp`](../libs/cqrs/examples/minimal.cpp). Интерфейс: Command, Handler, AutoMediator::send.
Проверки: `cqrs-consumer-minimal`, `cqrs-auto-missing`.

## X02. Flashcards: command/query discovery and explicit legacy compatibility (W03)

**PASS** · CQ01,CQ06,CQ09 · `release`.
Пример: [`libs/cqrs/tests/cqrs.cpp`](../libs/cqrs/tests/cqrs.cpp). Интерфейс: AutoMediator, Catalog, RequestTraits.
Проверки: `cqrs-library`, `cqrs-auto-writes-mismatch`.

## X03. One composition root, automatic policy application (W03)

**PASS** · CQ10–CQ17 · `release`.
Пример: [`src/registry.cppm`](../src/registry.cppm). Интерфейс: PolicySettings, DefaultPolicies, policyPlan.
Проверки: `cqrs-library`, `cqrs-auto-required-disable`.

## X04. Independent reflection utilities: extract descriptors, not arbitrary call graph (W02)

**PASS** · REF01–REF07 · `release`.
Пример: [`libs/reflection/tests/positive.cpp`](../libs/reflection/tests/positive.cpp). Интерфейс: publicFields, parameters, discover, qualifiedKey.
Проверки: `reflection-library`, `reflection-duplicate`, `reflection-callable`.

## X05. Static DI: dependency identity and const safety (W04)

**PASS** · DI01–DI08 · `release`.
Пример: [`tests/core_unit.cpp`](../tests/core_unit.cpp). Интерфейс: injection::Resolver / Accessor.
Проверки: `Mediator.ResolvesExplicitReferencesOnceInParameterOrder`, `injection-temporary`.

## X06. Notifications: multiple subscribers, zero subscribers, failure (W03/W11E)

**PASS** · CQ07,EX30–32 · `execution`.
Пример: [`libs/cqrs_execution/tests/notification_test.cpp`](../libs/cqrs_execution/tests/notification_test.cpp). Интерфейс: publish, publishAsync, publishParallel.
Проверки: `cqrs-library`, `cqrs-execution-notifications`.

## X07. JSON serialization as an independent library (existing + W02/W02E/W09)

**PASS** · REF08,UE23 · `release`.
Пример: [`libs/serialization/tests/serialization.cpp`](../libs/serialization/tests/serialization.cpp). Интерфейс: json::serialize, json::deserialize.
Проверки: `serialization-library`, `source-package-serialization`, `serialization-required-readonly`.

## X08. Object Mapping: explicit public projection (W05)

**PASS** · MAP01–03,MAP10 · `release`.
Пример: [`libs/mapping/tests/mapping.cpp`](../libs/mapping/tests/mapping.cpp). Интерфейс: mapping::project, explicit target fields.
Проверки: `mapping-library`, `mapping-private-source`.

## X09. Mapping nested objects, optional values and converter failures (W05)

**PASS** · MAP04–07 · `release`.
Пример: [`libs/mapping/tests/mapping.cpp`](../libs/mapping/tests/mapping.cpp). Интерфейс: nested paths, optional/vector and conversion.
Проверки: `mapping-library`, `mapping-narrowing`, `mapping-borrow-temporary`.

## X10. Reusing validation rules (W06)

**PASS** · VAL01–04 · `release`.
Пример: [`libs/validation/tests/groups.cpp`](../libs/validation/tests/groups.cpp). Интерфейс: RuleSet, Use and normalized validation.
Проверки: `validation-groups`, `validation-group-cycle`.

## X11. Strong types: explicit checked construction (W06)

**PASS** · VAL05–10 · `release`.
Пример: [`tests/strong_wire.cpp`](../tests/strong_wire.cpp). Интерфейс: ValidatedValue::create, checked scalar.
Проверки: `StrongValues.PreserveUnicodeIdWhitespaceAndMoveInvariant`, `validation-group-unchecked`.

## X12. Unified errors: independent codes, common protocol (W02E)

**PASS** · UE01–06 · `release`.
Пример: [`libs/errors/tests/positive.cpp`](../libs/errors/tests/positive.cpp). Интерфейс: ErrorDomain, descriptor, Result.
Проверки: `errors-library`, `errors-metadata-required`, `source-package-errors`.

## X13. Boundary conversion and safe public errors (W02E/W08)

**PASS** · UE11–14,ERR01–04 · `release`.
Пример: [`tests/http_error_projection.cpp`](../tests/http_error_projection.cpp). Интерфейс: typed boundary conversion / public HTTP projection.
Проверки: `errors-conversion-boundary`, `HttpErrorProjection.MapsEveryDomainCodeAndNeverLeaksSanitizedDetails`.

## X14. HTTP: annotate one GET controller (W07–W09)

**PASS** · HTTP01–04,OA01 · `release`.
Пример: [`src/controllers/health.cppm`](../src/controllers/health.cppm). Интерфейс: reflected GET handler and typed parameter.
Проверки: `http-descriptor-shadow`, `http-controller-module-discovery`, `http-api`.

## X15. HTTP: body + path + query, distinct parsing/validation (W08)

**PASS** · HTTP06–10 · `release`.
Пример: [`src/http/binding.cppm`](../src/http/binding.cppm). Интерфейс: path/query/body argument plans.
Проверки: `http-api`, `http-desc-double-body`, `generated-http-boundaries`.

## X16. HTTP: explicit multi-status response (W08–W09)

**PASS** · HTTP12,OA06 · `release`.
Пример: [`src/controllers/study.cppm`](../src/controllers/study.cppm). Интерфейс: AddReview dynamic status projection.
Проверки: `http-api`, `openapi-consistency`.

## X17. OpenAPI: offline generation from endpoint descriptors (W09)

**PASS** · OA01–10 · `release`.
Пример: [`tools/openapi_generation.cppm`](../tools/openapi_generation.cppm). Интерфейс: generate-openapi, shared descriptor registry.
Проверки: `openapi-consistency`, `openapi-registry-mutation`.

## X18. SQLite named/positional parameter binding (W10)

**PASS** · SQL01–06 · `release`.
Пример: [`libs/sqlite_mapping/tests/sqlite.cpp`](../libs/sqlite_mapping/tests/sqlite.cpp). Интерфейс: StatementView::bindAll / bindNamed.
Проверки: `sqlite_mapping-library`, `sqlite-map-unsupported-bind`.

## X19. SQLite result mapping and cardinality (W10)

**PASS** · SQL07–10 · `release`.
Пример: [`libs/sqlite_mapping/tests/sqlite.cpp`](../libs/sqlite_mapping/tests/sqlite.cpp). Интерфейс: one, optional, many, execute.
Проверки: `sqlite_mapping-library`, `sqlite-map-owning-row`.

## X20. Automatic test generation: boundaries, not business oracle (W11)

**PASS** · TEST01–06 · `release`.
Пример: [`tests/generated_boundaries.py`](../tests/generated_boundaries.py). Интерфейс: bounded deterministic case provider and independent oracle.
Проверки: `generated-http-boundaries`.

## X21. CQRS Execution: schedule the existing synchronous pipeline (W11E/E1)

**PASS** · EX10–15,EX19–21 · `execution`.
Пример: [`examples/flashcards_execution.cpp`](../examples/flashcards_execution.cpp). Интерфейс: scheduleSend, schedulePublish.
Проверки: `cqrs-execution-scheduled`, `flashcards-execution-sqlite`.

## X22. Native Sender Handler: compose without internal sync_wait (W11E/E2)

**PASS** · EX06–09,EX16–18 · `execution`.
Пример: [`libs/cqrs_execution/tests/fixture.cppm`](../libs/cqrs_execution/tests/fixture.cppm). Интерфейс: SenderHandler, makeMediator, sendAsync.
Проверки: `cqrs-execution-native`, `cqrs-execution-wrong-value`.

## X23. Workflow D: a completely typed read-only composition (W11G/G0–G6)

**PASS** · WG04,WG09,WG28,WG34,WG51 · `workflow-sync` и `workflow-execution`.
Пример: [`examples/workflow_definition.cppm`](../examples/workflow_definition.cppm). Интерфейс: invoke, parallel, transform and actual Application.
Проверки: `flashcards-workflow-sqlite`, `workflow-registered`, `workflow-async-registered`.

## X24. Structured branch with identical output type and explicit retained state (W11G)

**PASS** · WG10–14,WG24 · `workflow-sync`.
Пример: [`libs/cqrs_workflow/tests/sync.cpp`](../libs/cqrs_workflow/tests/sync.cpp). Интерфейс: branch, retain, typed join.
Проверки: `workflow-sync`, `workflow-arm-type`.

## X25. General named DAG within the same DSL (W11G/G2–G6)

**PASS** · WG17–23,WG40 · `workflow-execution`.
Пример: [`libs/cqrs_workflow_execution/tests/async.cpp`](../libs/cqrs_workflow_execution/tests/async.cpp). Интерфейс: graph, node, from, output, graphPlan.
Проверки: `workflow-async`, `workflow-cycle`, `workflow-missing-port`, `workflow-orphan`.

## X26. Subgraphs, filter, collection and typed output (W11G/G1/G9)

**PASS** · WG13,WG15–16 · `workflow-execution`.
Пример: [`tests/workflow_collection_oracle.cpp`](../tests/workflow_collection_oracle.cpp). Интерфейс: subgraph, filter, bounded forEach.
Проверки: `workflow-collection-oracle-sync`, `workflow-collection-oracle-sender`, `workflow-filter-needs-optional`, `workflow-max-depth`.

## X27. Expected-error recovery vs execution failure (W11G/G7)

**PASS** · WG30–33,WG41–44 · `workflow-execution`.
Пример: [`libs/cqrs_workflow_execution/tests/async.cpp`](../libs/cqrs_workflow_execution/tests/async.cpp). Интерфейс: recover, explicit expected failure and noexcept finally.
Проверки: `workflow-sync`, `workflow-async`, `workflow-trace`.
Связываемая причина видна в typed trace; cleanup не допускает броска или скрытого expected, запускается один раз после дожидания и не скрывает реальный COMMIT.

## X28. Transaction scope and rollback-only (W11G/G8)

**PASS** · WG45–49 · `workflow-execution`.
Пример: [`examples/flashcards_workflow_transaction.cpp`](../examples/flashcards_workflow_transaction.cpp). Интерфейс: transaction(Nesting::share), rollback-only.
Проверки: `flashcards-workflow-transaction`, `workflow-no-transaction-capability`.

## X29. Safe retry, stop and deterministic fan-in (W11E/W11G)

**PASS** · EX24–29, WG38–50 · `workflow-execution`.

Проверки на `efad5a7`: [retry и отмена](../libs/cqrs_execution/tests/retry.cpp),
[допущенные ветви и порядок результатов](../libs/cqrs_workflow_execution/tests/fan_in.cpp),
[отмена на границе commit в SQLite](../examples/flashcards_execution.cpp),
[повтор после подтверждённого отката и запрет повтора при неопределённом commit](../examples/flashcards_workflow_transaction.cpp).
Полные прогоны подтверждают отрицательные проверки вложенного и небезопасного retry.
Под каждым из ASan, UBSan и TSan семь тестов с отменой, retry, fan-in
и двумя реальными сценариями SQLite прошли по 50 повторов.
Доказательства: `W13/final-efad5a71ed44/x29-workflow-{asan,ubsan,tsan}.{log,pass}`.

## X30. Workflow introspection and visualization (W11G/G10)

**PASS** · WG52–54 · `workflow-execution`.
Пример: [`examples/flashcards_workflow_inspect.cpp`](../examples/flashcards_workflow_inspect.cpp). Интерфейс: describe, toDot, toMermaid, runTraced; dev workflow graph.
Проверки: `workflow-inspection`, `workflow-diagram`, `workflow-trace`, `workflow-async-trace`.
Оба вида трассы, ограниченные метаданные и реальный CLI подтверждены; неизвестное имя и небезопасная перезапись отвергаются.

## X31. Build, install and consume only what is needed (W01/W12/W13)

**PASS** · PKG01–08,EX33–34,WG55–56 · `workflow-execution`.
Пример: [`tests/optional_consumer.py`](../tests/optional_consumer.py). Интерфейс: add_subdirectory, offline FetchContent, relocated find_package.
Проверки: `cqrs-workflow-consumer-source`, `cqrs-workflow-consumer-fetch`, `cqrs-workflow-consumer-installed`, `cqrs-workflow-sender-consumer-source`, `cqrs-workflow-sender-consumer-fetch`, `cqrs-workflow-sender-consumer-installed`.
На `482a5da` пройдены все четыре Release-развёртывания: OFF/OFF 209/209, только Execution 237/237, только синхронные графы 260/260, совместный sender 337/337. В совместном режиме прошли все девять проверок пакетов трёх опциональных библиотек. Установленные потребители собрали собственные BMI после переноса. Доказательства: `W13/final-482a5da7cf33/*-final.xml`.

## X32. Full end-to-end demonstration and definition of consumer success (W13)

**PASS** · FIN05,FIN08,HTTP16,SQL11 · `release`.
Пример: [`tests/differential_contract.py`](../tests/differential_contract.py). Интерфейс: CreateDeck via controller, Application, SQL and response DTO.
Проверки: `http-api`, `http-descriptor-shadow`, `openapi-consistency`.
На кандидате 85a38f9 совпали 148 HTTP/SQLite записей, прошли 127 проверок живых ответов и Chromium на неизменённом frontend.
