# Error protocols and application boundaries

| Failure | Channel | Handling |
|---|---|---|
| Invalid reflected metadata or converter | Compile-time diagnostic | Reject before running the affected plan |
| Expected rejected operation | `std::expected<T, E>` | Keep its concrete error type |
| Known storage exception | Explicit boundary adapter | Keep the prior unavailable/internal classification |
| Unexpected exception | Existing application boundary | Return the prior sanitized internal result |
| Programming invariant | C++ contract | Preserve existing enforced termination |
| Sender infrastructure failure and cancellation | Separate `set_error(exception_ptr)` and `set_stopped()` channels | Do not convert them into a business rejection or a retry |

Flashcards keeps the original six `ErrorCode` values and `Error` fields.
The reflected names describe internal identities, and do not replace the
existing HTTP status and message mapping. Unknown enum values are not
indexed into a table or projected to HTTP by the metadata module.

`StorageBoundary` classifies ordinary operations through the original
storage-error function; `HealthStorageBoundary` preserves the previous
health-specific unavailable result. The application and transaction
behavior reuse these adapters. Neither adapter retries, changes transaction
ownership, copies native exception text nor emits a log. The generic
collector and diagnostic record are available for later phases; production
validation limits and log format remain unchanged.

A category alone is not a retry instruction or an HTTP status. Retry considers idempotency, admission, confirmed rollback and known commit
outcome. The sender and workflow boundaries keep the same rule: an unknown
commit does not cause replay. The generic workflow executor allows explicit
retry for replay-safe read-only scopes. The separate `retryTransaction`
path can restart an independent whole owner only after an affirmative
rollback from the driver, a fresh input and an explicit typed retry
decision. Writes and transaction bodies are never replayed implicitly.

## Child errors and fallback

A workflow defaults to the exact root error type. A child with another
error domain needs `cqrs::workflow::invokeWithError<Request, Boundary>`
and an explicit direct `errors::Converter<ChildError, RootError, Boundary>`.
Neither assignment-compatible types nor two concatenated converter
specializations are selected automatically. The typed result owns its
error payload. Conversion occurs on the business expected channel only;
child exceptions and stop still reach the caller through their original
channels. The compile diagnostics and a runtime fixture are in
[workflow_typed_error_oracle.cpp](../tests/workflow_typed_error_oracle.cpp).

A recovery predicate only sees a rejected expected result. The fallback
uses a const view during its lexical scope. A nonmatch leaves the original
result unchanged. A fallback that itself returns a failure produces the
fallback's typed result; with a trace enabled, both the original and the
fallback's code and node path remain visible, without payload text.
The observer cannot change a committed result or expose a new REST field.

## Стадия и адрес отказа в графе

Трасса теперь записывает структурированный этап отдельно от состояния
и кода: mapping, dispatch, conversion, condition, join, cleanup,
transaction/commit и другие. Например, исключение из аргументного
mapper остаётся инфраструктурным исключением на стадии mapping;
исключение из самого обработчика фиксируется на dispatch. Обычный
expected-отказ содержит безопасную пару domain/code, ссылается на тот
же узел и не попадает в канал исключений. Неутверждённый драйвером
этап не угадывается по одному тексту или признаку uncertainty.

У аффинного адаптера `workflowEffect()` сообщает установленный исход,
а `workflowStage()` при наличии отмечает именно фазу, которую он
действительно достиг. Доменное значение остаётся во владеющем
`std::expected`; трасса не хранит текст исключения, тело запроса,
сырой SQL и не меняет REST. Два реальных режима демонстрирует
[workflow_stage_oracle.cpp](../tests/workflow_stage_oracle.cpp).

## Рабочие примеры и проверки

- [Адаптер SQLite](../src/error_conversion.cppm) объявляет две разные
  границы преобразования одного `StorageFailure`: обычную операцию и
  health. Они сохраняют прежнюю классификацию ответа.
- [Тесты модуля errors](../libs/errors/tests/positive.cpp) проверяют
  явные преобразования, типизированный результат и работу с владением.
  [Отрицательные тесты](../libs/errors/tests/negative.cpp) проверяют,
  что неоднозначное или недопустимое описание обнаруживается при сборке.
- [Пример ошибки дочернего шага](../tests/workflow_typed_error_oracle.cpp)
  показывает перенос владеющих данных в выбранный тип ошибки и отдельно
  проверяет исключение и остановку для sender-исполнителя.
- Для модульной библиотеки нужен GCC 16.2.1 с соответствующим libstdc++
  и CMake 4.5 или новее. Набор ошибок работает без stdexec; этот
  поставщик нужен только для соответствующих опциональных профилей.
