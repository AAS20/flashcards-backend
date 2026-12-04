# Регрессии предыдущих итераций Flashcards

Это приложение к [матрице v1.3](automation-acceptance.ru.md), не замена
старого отчёта. Идентификаторы AC-01–AC-45 восстановлены из исторической
матрицы в отчёте рефакторинга (тогда `d7b7a00`). Старые PASS, включая
Docker и браузер, не переносятся автоматически. Статус здесь относится к
перечисленным срезам, не к будущей финальной приёмке.

Обозначения:
- **R**: `3a57b70`, чистый архив, `ctest --output-on-failure --output-junit …`,
  205/205; `W13/merged-3a57b70/archive-release.xml`.
- **E**: `84b77c0`, совмещённый workflow/execution, 245/245;
  `W13/recovery/combined-current.xml`. Тесты HTTP взяты не из этого профиля.
- **H**: дифференциальные 148 записей HTTP/SQLite и отдельная официальная
  валидация 127 ответов (`W13/differential-expanded`,
  `W13/original-live-schema-detail.log`, критерии OA09/FIN05).
- **P**: production lint, тесты, версия frontend `6261409`, сборка, CORS
  и реальное подключение к API проверены без изменений frontend.
  Это не повтор исторического Chrome-сценария на Docker.
- **S**: исходный код/директории относительно `ac4328d`. Метод
  `tools/verification/source_delta.py`; отчёт `W13/recovery/source-delta.json`.
- **A**: actionlint 1.7.7 локально, `W13/original-actionlint.log`.
  Никаких удалённых запусков, без прохождения Docker-стадий.

| ID | Регрессия | Текущая проверка | Ограничение или факт |
| --- | --- | --- | --- |
| AC-01 | Самостоятельный CQRS | PASS | R: source-package-cqrs, consumer-source/fetch/installed. |
| AC-02 | Самостоятельная сериализация | PASS | R: source-package-serialization, consumer-source/fetch/installed. |
| AC-03 | Самостоятельная валидация | PASS | R: source-package-validation, consumer-source/fetch/installed. |
| AC-04 | Нативные именованные модули | PASS | R: архивная сборка приложения, std-module-compatibility, module-discovery. |
| AC-05 | 14 обработчиков с нативным обнаружением | PASS | S, R: 14 обработчиков, типы Command/Query теперь независимы от связывания; legacy Handler<Request> проверен отдельно. |
| AC-06 | Рефлексия без ручной таблицы | PASS | R: reflection-library и cqrs-library; S: единый модуль reflection, без генерации CQRS-реестра. |
| AC-07 | Несколько корней discovery | PASS | R: cqrs-library; REF03 дополнительно проверяет alias/перекрывающиеся корни. |
| AC-08 | Обработчики нескольких модулей | PASS | R: cqrs-library, раздельные модули example и other. |
| AC-09 | Добавление, rename, удаление модуля | PASS | R: module-discovery и http-controller-module-discovery. |
| AC-10 | Каталог запросов и связывание | PASS | R: cqrs-auto-missing, cqrs-auto-duplicate, cqrs-library; ручной каталог production заменён рефлексивным. |
| AC-11 | Consteval-реестр и диагностики | PASS | R: cqrs-signature, cqrs-result, cqrs-auto-unmarked, cqrs-auto-by-value. |
| AC-12 | Повтор или пропуск обработчика | PASS | R: cqrs-missing, cqrs-duplicate и два inferred-варианта. |
| AC-13 | HTTP использует фасад | PASS | R: http-api, core-тесты; S: adapter вызывает Application, не конкретный handler. |
| AC-14 | Пользовательские политики | PASS | R: cqrs-library, cqrs-custom-mandatory. |
| AC-15 | Набор обязательных политик | PASS | CQ10–CQ12: четыре эффективных политики у всех 14; R: ошибочные выключения и конфликты. |
| AC-16 | SQLite concurrency/rollback/commit | PASS | R: SqliteTest.ConcurrentUuidRequestsInsertOnlyOnceAcrossConnections, ConcurrentEditAndReviewNeverLeaveAnOldRating, DbFailureAfterUpdatingCardRollsBackRevisionAndReviews, FailedCommitDoesNotSaveTheOperation. |
| AC-17 | Публикация уведомлений | PASS | R: cqrs-library; E: cqrs-execution-notifications. |
| AC-18 | Выходной DTO | PASS | R: serialization-library, http-api и generated-http-boundaries; H: сохранён формат. |
| AC-19 | Входной DTO и ошибки | PASS | R: serialization-library, http-api, generated-http-boundaries. |
| AC-20 | Без ручного разбора и дублирующих адаптеров | PASS | S: проверены production-дескрипторы и mapper; R: интеграционные HTTP-тесты. |
| AC-21 | Названия полей и коллизии | PASS | R: serialization-library, serialization-duplicate, serialization-annotation. |
| AC-22 | Вложенные DTO/коллекции | PASS | R: serialization-library, вложенный образец со строковыми ключами и массивом. |
| AC-23 | IdCodec в JSON и схемах | PASS | R: StrongValues.CodecUsesUnderlyingScalarAndSharedSchemaHints, openapi-consistency. |
| AC-24 | Ошибочная метаинформация | PASS | R: serialization-duplicate/conflict/converter/flatten. |
| AC-25 | Структурированная диагностика JSON | PASS | R: serialization-library, HttpErrorProjection.MapsEveryDomainCodeAndNeverLeaksSanitizedDetails; H. |
| AC-26 | Правила валидации | PASS | R: validation-library, RequestValidation.NormalizesUuidsAndReportsEveryInvalidField. |
| AC-27 | Валидация раньше SQLite | PASS | R: SqliteTest.UnavailableDbIsNotAnEmptyCollectionAndValidationRunsFirst. |
| AC-28 | Общие типовые ограничения | PASS | R: StrongValues.CodecUsesUnderlyingScalarAndSharedSchemaHints, TextValidation.*, validation-groups. |
| AC-29 | Различные проекции схем | PASS | R: serialization-library, openapi-library, openapi-consistency. |
| AC-30 | OpenAPI и показ Swagger | PARTIAL | R и H: формат и 14 операций; новый Firefox-прогон Swagger не подтверждён. |
| AC-31 | Старый и новый HTTP-результат | PASS | H: сравнение независимых процессов, не только дескрипторов. |
| AC-32 | HTTP 14 операций/статусы | PASS | R: http-api, generated-http-boundaries; H: 127 ответов против схем. |
| AC-33 | Миграция и повторный запуск SQLite | PASS | R: SqlitePersistence.ReopenDoesNotResetDataOrMigrationVersion, SqliteMigration.FailureRollsBackAndStopsStartup; SQL исходной миграции не менялся. |
| AC-34 | Поля DTO и ограниченные проекции | PASS | R: serialization-library, serialization-required-readonly, generated-http-boundaries. |
| AC-35 | Контракты и диагностика отказа | PASS | R: contracts-valid/pre/post/invariant и format-syntax. |
| AC-36 | Исторические ручные проверки | PARTIAL | R: 205/205, TEST05 подтверждает современные ручные тесты; точное соответствие исходных 20 имён и контейнерный прогон не проверены. |
| AC-37 | Позитивные проверки разных уровней | PASS | R: модули, внешние потребители, SQLite, HTTP, схемы. |
| AC-38 | Сборочные отказы по причине | PASS | R: текущий набор compile-negative успешно воспроизводит ожидаемые диагностики; это не прежний итог 18. |
| AC-39 | Семантические HTTP-сценарии | PASS | R: http-api; H: дифференциальные записи и живые схемы. |
| AC-40 | Chrome с текущим Docker | BLOCKED | P: клиент неизменён, локальный API доступен; контейнер и историческая связка не повторены. |
| AC-41 | Docker CTest и том после рестарта | BLOCKED | FIN06: CLI установлен, daemon не может открыть сокет. Native SQLite не заменяет volume smoke. |
| AC-42 | CI и местный повтор его стадий | PARTIAL | A: синтаксис корректен, отдельные тестовые стадии повторены без контейнера; Docker-стадии не выполнены. |
| AC-43 | Документация трёх библиотек | PASS | S: английские README и описание архитектуры присутствуют; Doxygen на `3a57b70` построен, ограничение enum описано отдельно. |
| AC-44 | Без старого посредника и ручного каталога | PASS | S: производственный каталог выведен из C++26-метаданных; R: старый внешний API остаётся совместимым. |
| AC-45 | Docker обслуживает реальные HTTP-запросы через библиотеки | BLOCKED | R и H подтверждают нативный сервер; сборки/запуска текущего контейнера не было. |

**Поздняя стабилизация:** точные AC-01–55, CM-01–55 и RD-01–45 найдены
в историческом архиве. Смотри [отдельное сопоставление 155 строк](legacy-stabilization-regression.ru.md).
Номера AC двух матриц относятся к разным итерациям и не взаимозаменяемы.
Внешние исторические проверки из [учебной матрицы](academic-acceptance.md)
не объявлены повторно пройденными на локальной ветке.
