# Приёмка Flashcards

Тема № 11 «Карточки для запоминания». Основания для проверки — «Темы
курсовой работы», «Разработка серверного приложения с CI/CD» и
«Разработка интерфейса для сервера» (ЛР4). Критерии КП и ТП взяты из
ТЗ Flashcards 1.0. Основания для академических требований проверены по
исходным заданиям, версия приложения — по сборкам и фактическим запускам.

## Учебные требования

| ID и источник | Статус | Проверка и доказательство | Файлы и ссылки |
| --- | --- | --- | --- |
| Тема 11, «Темы», стр. 1–2. Два связанных сценария | PASS | В Chrome на Pages создан набор с тремя карточками. Первый проход дал 66,7%, повтор только незапомненной карточки дал 100%. | [Сценарии в отчёте](coursework-report.md), [frontend Pages](https://aas20.github.io/flashcards-frontend/) |
| К-01, «Курсовая», стр. 1. Публичный серверный репозиторий, применение общедоступной LLM | PASS | Анонимный клон собран. ChatGPT использован через Codex для разработки кода и документации. | [Backend](https://github.com/AAS20/flashcards-backend), [отчёт](coursework-report.md) |
| К-02, стр. 1. Dockerfile в корне, локальная сборка и запуск | PASS | Docker собрал образ и выполнил 71 CTest. Smoke-тест подтвердил HTTP 200, запись и чтение, повторный запуск с тем же томом. | [Dockerfile](../Dockerfile), [smoke-тест](../scripts/smoke_image.sh), [команды](../README.md) |
| К-03, стр. 1. Автоматические тесты серверной логики | PASS | Локальный чистый Release и профили ASan, UBSan и TSan дали по 71/71. Интеграционные тесты проверяют SQLite, ошибки, конкурентные операции и откат транзакций. | [Тесты SQLite](../tests/core_integration.cpp), [HTTP](../tests/http_test.py), [отчёт CI](https://github.com/AAS20/flashcards-backend/actions/runs/46171699369) |
| К-04, стр. 1. OpenAPI, HTML Swagger UI и применение LLM при подготовке | PASS | Генерация дала побайтно совпадающую спецификацию. Проверены OpenAPI 3.1, 14 операций, схемы и примеры HTTP. На Pages отрисовались все 14 операций. | [Проверка](../tests/verify_openapi.py), [страница](site/index.html), [Swagger UI](https://aas20.github.io/flashcards-backend/), [OpenAPI](https://aas20.github.io/flashcards-backend/openapi.yaml) |
| К-05, стр. 1. GitHub Actions и тесты при Pull Request | PASS | Фактический PR прошёл форматирование, сборку и тесты CTest/OpenAPI, GCC analyzer. | [Workflow](../.github/workflows/backend.yml), [PR № 1](https://github.com/AAS20/flashcards-backend/pull/1), [запуск](https://github.com/AAS20/flashcards-backend/actions/runs/46171776330) |
| К-06, стр. 1. Main публикует Swagger на Pages и образ в GHCR | PASS | На GitHub-hosted runner прошли сборка, публикация образа и развёртывание Pages. Публичный Swagger отвечает HTTP 200, источник Pages — Actions. | [Workflow](../.github/workflows/backend.yml), [запуск](https://github.com/AAS20/flashcards-backend/actions/runs/46171699369), [Swagger UI](https://aas20.github.io/flashcards-backend/) |
| К-07, стр. 1. Публичный образ без авторизации | PASS | Пакет виден без входа. С изолированной пустой конфигурацией Docker скачаны `latest` и тег полного SHA одного и того же манифеста. Контейнер прошёл smoke-тест. | [Образ GHCR](https://github.com/AAS20/flashcards-backend/pkgs/container/flashcards-backend), [запуск](../README.md) |
| К-08, стр. 1. URL Swagger в поле Website | PASS | Поле Website серверного репозитория указывает на HTTPS-страницу Swagger. | [Backend](https://github.com/AAS20/flashcards-backend) |
| К-09, стр. 2. Отчёт с пятью разделами | PASS | Документ описывает функции, выбор технологий, тесты, пайплайны и настройки GitHub. Добавлены ER-диаграмма и фактические скриншоты. | [Курсовой отчёт](coursework-report.md) |
| Л-01, «ЛР4», стр. 1. Отдельный публичный проект Node.js, применение общедоступной LLM | PASS | Анонимный клон собран по lockfile. ChatGPT использован через Codex для разработки frontend. | [Frontend](https://github.com/AAS20/flashcards-frontend), [package.json](https://github.com/AAS20/flashcards-frontend/blob/main/package.json), [отчёт](coursework-report.md) |
| Л-02, стр. 1. Ввод адреса сервера и localStorage | PASS | Chrome на Pages подключился к опубликованному контейнеру на loopback. Адрес восстановился после перезагрузки. Второй адрес переключил экземпляр и сохранился после обновления. | [Тесты клиента](https://github.com/AAS20/flashcards-frontend/blob/main/src/App.test.tsx), [сайт](https://aas20.github.io/flashcards-frontend/) |
| Л-03, стр. 1. Сборка, тесты и дополнительные проверки | PASS | Локально прошли установка из lockfile, TypeScript, ESLint, 6/6 Vitest и production-сборка. Те же команды проверки реализованы в CI. | [README frontend](https://github.com/AAS20/flashcards-frontend#readme), [main CI](https://github.com/AAS20/flashcards-frontend/actions/runs/46172517506) |
| Л-04, стр. 1. Не менее двух проверок PR | PASS | В фактическом PR независимо прошли Vitest, ESLint и production-сборка, включающая TypeScript. | [Workflow](https://github.com/AAS20/flashcards-frontend/blob/main/.github/workflows/frontend.yml), [PR № 1](https://github.com/AAS20/flashcards-frontend/pull/1), [запуск](https://github.com/AAS20/flashcards-frontend/actions/runs/46171782141) |
| Л-05, стр. 1. Сборка и публикация frontend из main через Actions; Website | PASS | GitHub Actions развернул Pages из `main`. Поле Website указывает на него. HTML и JS/CSS под префиксом `/flashcards-frontend/` ответили 200. | [Main CI](https://github.com/AAS20/flashcards-frontend/actions/runs/46172517506), [репозиторий](https://github.com/AAS20/flashcards-frontend), [сайт](https://aas20.github.io/flashcards-frontend/) |
| Л-06, стр. 1. Имя образа и запуск в README | PASS | Команды задают loopback, порт, том и разрешённый origin. Образ скачан анонимно, приложение работало на Pages с этим контейнером. | [README frontend](https://github.com/AAS20/flashcards-frontend#readme), [руководство](defense-guide.md) |
| Л-07, стр. 2. Подготовка демонстрации | PASS | Запуск, навигация и сама последовательность проверены. Готовы сценарий, вопросы, инструкции онлайн и офлайн. | [Руководство](defense-guide.md) |
| Л-08, стр. 2. Проверка преподавателем на защите | NOT VERIFIED | Работа преподавателя проводится на защите. Все технические условия воспроизведены заранее. | [Порядок демонстрации](defense-guide.md) |

## Критерии ТЗ

| Критерий | Статус | Результат и доказательство |
| --- | --- | --- |
| КП-01. Создание, редактирование и чтение набора | PASS | В Chrome список и отредактированный набор сохранились после обновления. HTTP-тест проверяет полный CRUD. |
| КП-02. Пустые и слишком длинные поля | PASS | HTTP и CTest проверили ошибки 422 и состояние хранилища после отклонения. |
| КП-03. Карточка в отсутствующем наборе | PASS | Проверены HTTP 404 и ограничение внешнего ключа при попытке записать осиротевшую карточку. |
| КП-04. Три оценки и 66,7% | PASS | HTTP проверяет N=3, U=0, R=2, F=1. Значение 66,7% подтверждено на экране. |
| КП-05. Повтор незапомненной карточки | PASS | В браузере открылась одна карточка, итог 100%. CTest проверил пустую очередь после оценки. |
| КП-06. Тренировка пустого набора | PASS | Пустой список подтверждён SQLite и HTTP, пустое состояние — в браузере. |
| КП-07. Изменение оценённой карточки | PASS | Тесты подтвердили рост редакции, удаление оценок и переход к состоянию «новая». |
| КП-08. Оценка устаревшей редакции | PASS | API вернул 409. В браузере предложен перезапуск тренировки. Тесты проверили отсутствие новой оценки. |
| КП-09. Повтор UUID оценки | PASS | HTTP вернул прежний ID. Тесты проверили одну запись, в том числе при параллельном повторе. |
| КП-10. Удаление карточки и набора | PASS | В браузере сработали подтверждения. Тесты SQLite проверили каскад и состояние статистики. |
| КП-11. Потеря ответа при оценке | PASS | В браузерном тесте сервер записал оценку, соединение было прервано, а UI сохранил позицию. Повтор с тем же UUID завершился без дублирования. |
| ТП-01. Чистая сборка обоих приложений | PASS | Проверены анонимные клоны, сборки, запуск backend и тесты frontend. |
| ТП-02. Dockerfile и health | PASS | Локальный и опубликованный образы запустили сервер без внешних сервисов. `/health` вернул 200. |
| ТП-03. Анонимный pull и сохранение SQLite | PASS | После скачивания из GHCR с пустой конфигурацией Docker запись сохранилась при повторном запуске с прежним томом. |
| ТП-04. PR-тесты | PASS | Фактические серверный и клиентский демонстрационные PR прошли указанные выше проверки. |
| ТП-05. Публикация из main | PASS | GitHub-hosted runners опубликовали GHCR, Swagger и frontend Pages. |
| ТП-06. Swagger и соответствие API | PASS | Публичный OpenAPI побайтно совпал с локально сгенерированным, отрисовались 14 операций. |
| ТП-07. Pages, контейнер и адрес | PASS | Chrome 158 с разрешением доступа к локальной сети взаимодействовал с HTTP API на loopback. OPTIONS вернул разрешённый origin. Для постороннего origin сервер вернул 403. |
| ТП-08. Предметные критерии и целостность | PASS | КП-01–11 проверены. CTest проверил каскады, конфликтующие записи и атомарный откат редакции и оценок. |
| ТП-09. Версии и экспериментальный C++26 | PASS | Зафиксированы версии. Проверены Reflection, Annotations, Contracts, модули проекта и `import std`. |

Тесты критериев находятся в [HTTP-наборе](../tests/http_test.py), [интеграции SQLite](../tests/core_integration.cpp),
[проверках сериализации](../tests/verify_schema_examples.py) и [тестах клиента](https://github.com/AAS20/flashcards-frontend/blob/main/src/App.test.tsx).

## Воспроизведение проверок

Локальный backend — GCC 16.2.1 (20261122), CMake 4.5.1, Ninja 1.13.2,
clang-format 23.1.5. Точные версии C++ и зависимостей для CI описаны
в [Dockerfile](../Dockerfile) и [CMake](../CMakeLists.txt). Локальный
frontend проверен на Node.js 26.13.1 и npm 12.2.3.
CI использует версию из [workflow](https://github.com/AAS20/flashcards-frontend/blob/main/.github/workflows/frontend.yml)
и фиксирует пакеты в [lockfile](https://github.com/AAS20/flashcards-frontend/blob/main/package-lock.json).

~~~bash
./dev format --check
./dev rebuild --preset release --jobs 6 -D FLASHCARDS_BUILD_CXX26_PROBE=ON
./dev --preset release --jobs 4 test --full
./dev --preset release openapi
for profile in asan ubsan tsan; do
  ./dev --preset "$profile" --jobs 4 build
  ./dev --preset "$profile" --jobs 4 test --full
done
docker build --progress=plain -t flashcards-backend:academic-local .
bash scripts/smoke_image.sh flashcards-backend:academic-local
~~~

Проверка формата сопоставляет эталонный и повторный вывод и проверяет
сохранность токенов в C++26-фикстурах. В 71 CTest входят 35 компиляционных
проверок с ожидаемым отказом и отдельная группа из четырёх HTTP-сценариев.
Схема API и миграция SQLite сверены с версией до публикации.

~~~bash
npm ci
npx --no-install tsc --noEmit
npm run lint
npm test
npm run build
~~~

Для первого публичного backend-коммита `0e601313b173563027ed0fbc39104443548c36a8`
оба тега образа указывали на
`sha256:893577eaf43d7495073b8db210e30ce42777047442e992aad5fb28d4dfe2b51f`.
Это исходный артефакт опубликованной проверки. Стабильные версии и дайджест
для защиты указаны в записях релиза каждого репозитория.

[Курсовой отчёт](coursework-report.md) · [Руководство по защите](defense-guide.md) · [Запуск](../README.md)
