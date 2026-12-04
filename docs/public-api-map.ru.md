# Карта публичных API и владения

Индекс [X01–X32](consumer-scenarios.ru.md) ведёт к реальным примерам и
отрицательным тестам. Каждый пакет описывает самостоятельную сборку.

| Модуль | Основные объявления | Граница |
| --- | --- | --- |
| [reflection](../libs/reflection/README.md) | Явные достижимые корни и нормализованные метаданные членов, аргументов и функций. | Не обнаруживает недостижимый модуль и не снимает контроль доступа. |
| [errors](../libs/errors/README.md) | `ErrorDomain`, `Name`, `Category`, `Severity`, `MessageKey`; точный `Converter<From, To, Boundary>`; `Collector`, `Diagnostic`. | Не угадывает HTTP-статус или Retry, не преобразует по цепочке. Диагностика не заимствует уничтоженную ошибку. |
| [injection](../libs/injection/README.md) | `Resolver`, `Accessor`, `Self`; слоты `Value` и `Dependency`. | Контекст и сервисы принадлежат вызывающему. Повтор, отсутствующая зависимость и неразрешённая const-мутация отвергаются. |
| [mapping](../libs/mapping/README.md) | `Mappable`, `ExplicitFields`, `Field`, `Ignore`, `Required`, `From`, `Flatten`, `Default`, `Converter`. | `project` только для безошибочного плана, `map` для типизированного отказа. `borrow` допускается только от живого lvalue. |
| [validation](../libs/validation/README.md) | `NotBlank`, `NotEmpty`, `MinLength`, `MaxLength`, `Min`, `Max`, `Range`, `Positive`, `NonNegative`, `Nested`, `PathName`, `Custom`; `RuleSet` и `Use`. | Не даёт права на запись. Нормализация зависит от явно переданного изменяемого аргумента, а не наличия схемы. |
| [serialization](../libs/serialization/README.md) | `Serializable`/`Deserializable`; `ExplicitFields`, `Field`, `Ignore`, `Required`, `ReadOnly`, `WriteOnly`, `OmitIfNull`, `OmitIfDefault`, `EnumAsString`, `Flatten`, `Name`, `Default`, `Converter`. | Не возвращает частичный DTO. Вход и выход различаются; произвольные C++-инициализаторы не служат опубликованной схемой. |
| [http.descriptors](../libs/http/README.md) | `Route`, `OperationId`, `Success`, `Failure`/`FailureSet`, `ResponseAdapter`; `Path`, `Query`, `Header`, `Cookie`, `Body`, `Inject`. Метаданные: `Tag`, `Summary`, `Description`, `Example`, `SchemaName`, `Choice`, `BodyDoc`, `ResponseDoc`, `Default`. | Это не парсер запросов. Источники ограничены рабочим адаптером. Владелец HTTP-кадра держит тело до возврата контроллера. |
| [openapi](../libs/openapi/README.md) | Схемы с типом, направлением, hints и стабильным именем. | Не запускает сервер и не загружает схему из сети. Имя не переопределяется для несовместимого типа. |
| [sqlite_mapping](../libs/sqlite_mapping/README.md) | `Row`, `Parameters`, `ExplicitFields`, `Field`, `Ignore`, `AllowExtraColumns`, `Name`, `Column`, `Parameter`, `Converter`; `bindAll`, `bindNamed`, `one`, `optional`, `many`. | Не интерполирует SQL и не владеет DB, prepared statement или transaction. Строки результата владеющие. |
| [cqrs](../libs/cqrs/README.md) | `Command`/`Query`/`Notification` образуют каталог. `Handler`, `NotificationHandler`, `Behavior`, `BehaviorFor`, `PolicySettings`, `DefaultPolicies`, `RequiredPolicies`, `AllowedOptOut`, `Disable`. | Нельзя отключить обязательную цепочку. `Cacheable`/ `Retry` не включены для production по умолчанию. |
| [cqrs.execution](../libs/cqrs_execution/README.md) | `SenderHandler`, `SenderNotificationHandler`, `IndependentSubscriber`, явный scheduler, `scheduleSend` или `makeMediator`. `observe`, `validated`, `retrySafe`. | Нет работы до допуска или внутренних воркеров. Контекст жив, пока им пользуется дочерняя операция. Native-транзакция с hop и неизвестный cache-эффект отвергаются. |
| [cqrs.workflow](../libs/cqrs_workflow/README.md) | `Workflow<Request>` регистрирует фабрику. `invoke`/ `invokeWithError`, `transform`, `sequence`/pipe, `branch`, `switchOn`, `filter`, `forEach`, `parallel`, `graph`, `retain`, `subgraph`, `recover`, `finally`, `transaction`, `retry`; `input`, `from`, `output` ссылаются на порты. | Не анализирует тело C++ callable; порты не выдают заимствованные view по умолчанию, условные ключи не покидают область. Sync fanout последователен. |
| [cqrs.workflow.execution](../libs/cqrs_workflow_execution/README.md) | `runAsync`/ `runAsyncTraced`, `parallelEffect`, `ParallelResource`, `parallelNamedWorkflowLimit`; транзакционная сессия значением. | Нет скрытой установки, async-миграции production или потери commit через следующий отменяемый шаг. |

Связки, которые нельзя смешивать: `Required` с `Default` в
сериализации или mapping; несколько источников одного HTTP-параметра;
`Ignore` с выбором поля mapping; `Command` одновременно с `Query`.
В enum-адаптере `ErrorMap` и `ErrorBinding` сопоставляют весь известный
набор HTTP-ошибок, но только в границе транспорта. Бизнес-классификатор
и `Converter` принадлежат другим границам и не задают HTTP-статус сами.

Проверенные пути для чтения кода:

- [CreateDeck](create-deck-walkthrough.ru.md) следует от кадра HTTP к
  валидации и репозиторию. [Тест владения](../tests/workflow_ownership_oracle.cpp)
  проверяет непередаваемые наружу view и один владеющий payload.
- [Границы ошибок](errors.md) и [точный invoke](../tests/workflow_invoke_oracle.cpp)
  различают typed expected, исключение и остановку.
- [Сессия SQLite](../examples/flashcards_workflow_transaction.cpp)
  проверяет токен участника, commit, rollback-only, late stop и cleanup.
- [Внешние пакеты](../tests/optional-consumer/CMakeLists.txt) собирают
  собственный BMI из модульных исходников за пределами исходной папки.
