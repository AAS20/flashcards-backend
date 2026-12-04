# Как читать backend Flashcards

## Первый проход: реальный запрос

1. `src/main.cpp` поднимает Drogon, SQLite и объект приложения.
2. `src/api.cpp` связывает живой HTTP-реестр с сервером.
   `src/controllers/` содержит описания методов, путей и DTO; список
   контроллеров собирается из CMake file set.
3. `src/http/routing.cppm` и `src/http/binding.cppm` выбирают маршрут,
   проверяют вход и создают типизированный кадр вызова.
4. `src/application.cppm` запускает CQRS. Настройки политики и
   привязки репозитория в `src/registry.cppm`; проверки и транзакция
   в `src/behaviors.cppm`. Прикладные операции находятся в
   `src/handlers/`.
5. Явный SQL хранится в `src/storage/`: `decks.cpp` для наборов,
   `cards.cpp` для карточек и `reviews.cpp` для повторений. Владелец
   соединения и транзакций
   в `src/storage/connection.cpp`. Адаптер представления подготовленного
   запроса в `src/storage/statement.cppm` не владеет им.
6. HTTP-ответ собирают DTO, кодек и явная карта ошибок. Offline
   генератор `tools/openapi.cpp` читает те же дескрипторы, что маршрутизатор.

```mermaid
flowchart TD
    Start[main / Drogon] --> HTTP[HTTP registry and typed request frame]
    HTTP --> App[Application / reflected CQRS]
    App --> Policies[Validation and existing transaction policies]
    Policies --> Handler[Typed handler and repository]
    Handler --> SQL[Handwritten SQL and typed binds]
    SQL --> Policies
    Policies --> HTTP
    Meta[Controller and DTO descriptors] --> HTTP
    Meta --> OpenAPI[Offline OpenAPI generator]
```

## Библиотеки и режимы

- `reflection`, `errors`, `injection`, `mapping`, `validation` дают
  общие механизмы без Drogon. `serialization` и `openapi` добавляют
  представление JSON и схему. `http` хранит дескрипторы, не сам сервер.
- `cqrs` собирает реестр и порядок политики до исполнения.
  `cqrs_execution` опционально добавляет реальные sender/receiver.
  Параллельное исполнение не появляется из-за подключения зависимости:
  планировщик и ограничение эффектов указываются явно.
- `cqrs_workflow` описывает типизированные графы и проверяет порты.
  `cqrs_workflow_execution` опционально исполняет эти графы через тот
  же поставщик sender/receiver. Синхронный граф не требует stdexec.
- `sqlite_mapping` проверяет параметры и storage class; возвращает
  владеющие данные, не продлевает соединение и не управляет транзакцией.

При расширении найдите ближайший fixture, затем README нужной
библиотеки. Внешний потребитель собирает свой BMI из установленных
модульных исходников. Скомпилированный BMI не переносится между сборками.

## Стабильные связи и жизненный цикл

Карта [публичных API](public-api-map.ru.md) поясняет аннотации и владение.

```mermaid
flowchart LR
    FileSet["CMake FILE_SET"] --> Scan["GCC P1689"]
    Scan --> Import["Упорядоченный агрегат import"]
    Import --> Route["C++26 HTTP registry"]
    Import --> CQRS["C++26 CQRS registry"]
    Route --> Router["Drogon"]
    Route --> Schema["Генератор OpenAPI"]
    CQRS --> Policy["План обязательных политик"]
```

```mermaid
sequenceDiagram
    participant H as Handler
    participant O as SQLite owner
    participant V as StatementView
    participant D as SQLite
    H->>O: Вызов репозитория в текущей транзакции
    O->>D: Prepare явного SQL
    O->>V: Заимствованный statement
    V->>D: Проверка формы и bind до step
    D-->>V: SQLite storage classes
    V-->>O: Владеющие C++ строки, числа и массивы
    O-->>H: Результат; очистка prepared statement у владельца
```

Порядок установки модулей (стрелка от зависимости к потребителю):

```mermaid
flowchart LR
    R[reflection] --> C[cqrs] --> E[cqrs_execution]
    R --> ER[errors] --> W[cqrs_workflow]
    C --> W
    W --> WE[cqrs_workflow_execution]
    E --> WE
    R --> S[serialization] --> O[openapi]
    R --> H[http]
    R --> V[validation]
    R --> M[mapping]
    R --> Q[sqlite_mapping]
    ER --> M
    ER --> Q
    I[injection]
```

[Решения](automation-decisions.md) ·
[Текущий статус](execution-checkpoint.md) ·
[Проверки приёмки](automation-acceptance.ru.md)
