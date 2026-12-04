# Flashcards Backend

Локальный REST-сервер для одной коллекции учебных карточек. Хранит наборы,
карточки и историю самооценок в SQLite. Клиент запускается из отдельного
репозитория `flashcards-frontend`. [Описание API](docs/site/openapi.yaml) ·
[Отчёт по курсовой](docs/coursework-report.md) ·
[Приёмка курсовой и ЛР4](docs/academic-acceptance.md)

## Сборка и запуск

Нужны GCC ≥ 16.2.1, CMake ≥ 4.4.2, Ninja, Git, pkg-config, SQLite и JsonCpp с заголовками,
OpenSSL, zlib, libuuid. Для тестов нужны GoogleTest ≥ 1.15 и Python ≥ 3.10.
CMake использует установленный Drogon 1.9.14 или загружает исходники той же
версии и Trantor по зафиксированной ревизии при первой конфигурации.

```bash
./dev configure --preset release
./dev build --preset release
./dev test --preset release --full
FLASHCARDS_PORT=8081 ./dev run --preset release
```

В другом терминале проверьте сервер и, при необходимости, загрузите
демонстрационные наборы отдельной командой.

```bash
curl -fsS http://127.0.0.1:8081/health
python3 scripts/seed_demo.py http://127.0.0.1:8081
```

Тесты ядра можно собрать отдельно с `-DFLASHCARDS_BUILD_HTTP=OFF`. Для
запуска установленного бинарника доступна команда
`./dev install --preset release --component runtime --prefix "$PWD/install"`.
Для компактной серверной сборки без тестов и генератора OpenAPI:

```bash
FLASHCARDS_CACHE_SLOT=server-only ./dev --preset release build \
  -D FLASHCARDS_BUILD_TESTS=OFF -D FLASHCARDS_BUILD_OPENAPI=OFF
```

Эти флаги не отключают HTTP API сервера. Для генерации документации и
полного набора тестов оставьте `FLASHCARDS_BUILD_OPENAPI=ON` (по умолчанию).
Подробности о CLI, профилях сборки и CLion приведены
в [руководстве разработчика](docs/development.md).

Сервер использует именованные модули. В `libs/` есть 13 отдельных
пакетов, включая опциональные графы и sender-исполнение.
[Карта API и владения](docs/public-api-map.ru.md) помогает найти
подходящую библиотеку, независимый пример и ограничения.

Подробнее о сборке библиотек и точках расширения написано в
[описании архитектуры](docs/architecture.md), [CQRS](libs/cqrs/README.md),
[сериализации](libs/serialization/README.md) и [валидации](libs/validation/README.md).

## Docker

Для запуска с [интерфейсом на GitHub Pages](https://aas20.github.io/flashcards-frontend/)
используйте образ проекта. Укажите `http://127.0.0.1:8081` в поле «Адрес сервера».

```bash
docker pull ghcr.io/aas20/flashcards-backend:latest
docker run --rm -p 127.0.0.1:8081:8080 \
  -v flashcards-data:/data \
  -e FLASHCARDS_CORS_ORIGINS="https://aas20.github.io,http://127.0.0.1:5173,http://127.0.0.1:4173" \
  ghcr.io/aas20/flashcards-backend:latest
```

Сборка образа из исходников:


```bash
docker build --tag flashcards-backend:local .
bash scripts/smoke_image.sh flashcards-backend:local
docker run --rm -p 127.0.0.1:8081:8080 \
  -v flashcards-data:/data flashcards-backend:local
```

В контейнере сервер слушает `0.0.0.0:8080`. Пример публикует порт
хоста `127.0.0.1:8081`, чтобы к нему мог подключиться клиент. Сервер использует
`/data/flashcards.db`. Данные сохраняются в именованном томе. Если вместо
тома монтируется каталог, его должен иметь возможность записывать
пользователь контейнера с UID и GID 10001. Привязка порта хоста к
`127.0.0.1` оставляет экземпляр доступным только локально.

## Настройки

| Переменная | По умолчанию | Назначение |
| --- | --- | --- |
| `FLASHCARDS_HOST` | `127.0.0.1` | Адрес прослушивания, в контейнере `0.0.0.0` |
| `FLASHCARDS_PORT` | `8080` | TCP-порт |
| `FLASHCARDS_DB` | `./flashcards.db` | Путь к SQLite, в контейнере `/data/flashcards.db` |
| `FLASHCARDS_MIGRATIONS` | Каталог сборки или установки | Путь к SQL-миграциям |
| `FLASHCARDS_CORS_ORIGINS` | `http://localhost:5173,http://127.0.0.1:5173,http://localhost:4173,http://127.0.0.1:4173` | Список разрешённых origin через запятую. Явное значение заменяет список по умолчанию |
| `FLASHCARDS_TLS_CERT`, `FLASHCARDS_TLS_KEY` | Пусто | PEM-сертификат и ключ для HTTPS. При включении TLS задаются вместе |

При старте сервер применяет миграции и только затем открывает порт. Для
проверки готовности используйте `GET /health`. Запросы с телом больше
64 КиБ отклоняются. Ответ с ошибкой на уровне HTTP-парсера может иметь
только статус 413 и заголовки самого парсера.

## Документация API

Маршруты и статусы берутся из тех же аннотаций контроллеров, что и HTTP-сервер.
В `docs/openapi-info.json` остаются общие сведения и переиспользуемые
компоненты. Схемы генерируются из DTO и их аннотаций. Для обновления статической копии
выполните следующие команды.

```bash
./dev openapi --preset release
cp build/release/openapi.yaml docs/site/openapi.yaml
./dev test --preset release --name openapi-consistency --full
```

```bash
python3 -m http.server 8000 --bind 127.0.0.1 --directory docs/site
```

Откройте `http://127.0.0.1:8000/`. Swagger UI использует версию 5.36.0
с CDN, спецификация лежит рядом с HTML. Чтобы вызывать API со страницы
документации, добавьте `http://127.0.0.1:8000` в список разрешённых origin
при запуске backend.

## Публикация на GitHub

- [Backend](https://github.com/AAS20/flashcards-backend) — [Actions](https://github.com/AAS20/flashcards-backend/actions) · [Swagger UI](https://aas20.github.io/flashcards-backend/).
- [Frontend](https://github.com/AAS20/flashcards-frontend) — [Actions](https://github.com/AAS20/flashcards-frontend/actions) · [сайт](https://aas20.github.io/flashcards-frontend/).

Оба репозитория используют GitHub Actions как источник Pages. В backend
на Pull Request запускаются юнит-тесты с кэшем сборки. После обновления
`main` workflow также собирает Docker-образ, проверяет запуск и сохранение
данных и только затем публикует его в GHCR с тегами коммита и `latest`.
После публикации образа workflow выкладывает Swagger UI из `docs/site`.
В настройках Pages источником должен быть GitHub Actions, а пакет GHCR
должен скачиваться без авторизации. Frontend выполняет Vitest, ESLint,
TypeScript и сборку Vite; основная ветка публикует `dist`.

## Подключение при защите

Откройте сайт интерфейса, введите `http://127.0.0.1:8081` и подтвердите
доступ к локальной сети, если браузер запросит его. Origin сайта
`https://aas20.github.io` указан в команде Docker выше. Подробный
сценарий и офлайн-вариант есть в [руководстве защиты](docs/defense-guide.md).

Для подключения по HTTPS используйте доверенный локальный сертификат,
включающий `localhost` и `127.0.0.1` в SAN. Создайте сертификат
с помощью `mkcert` и запустите собранный сервер с такими настройками.

```bash
FLASHCARDS_PORT=8443 \
FLASHCARDS_CORS_ORIGINS='https://aas20.github.io' \
FLASHCARDS_TLS_CERT=/path/to/local-cert.pem \
FLASHCARDS_TLS_KEY=/path/to/local-key.pem \
./build/release/flashcards-server
```

В интерфейсе введите `https://localhost:8443`. Браузер должен доверять
сертификату. Храните закрытый ключ вне Git и каталога сайта.

## Архитектура и дополнительные режимы

[Навигация по исходникам](docs/source-navigation.md) ·
[Как обрабатываются ошибки](docs/errors.md) ·
[Матрица проверок](docs/automation-acceptance.ru.md).
Сборка по умолчанию не требует поставщика senders/receivers.
[CQRS Execution](libs/cqrs_execution/README.md),
[типизированные графы](libs/cqrs_workflow/README.md) и
[асинхронный исполнитель графов](libs/cqrs_workflow_execution/README.md)
включаются отдельно. Синхронные графы не требуют stdexec.
