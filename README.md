# Flashcards Backend

Локальный REST-сервер для одной коллекции учебных карточек. Хранит наборы,
карточки и историю самооценок в SQLite. Клиент запускается из отдельного
репозитория `flashcards-frontend`. [Описание API](docs/site/openapi.yaml) ·
[Отчёт по курсовой](docs/coursework-report.md) ·
[Приёмка курсовой и ЛР4](docs/academic-acceptance.md)

## Сборка и запуск

Нужны GCC ≥ 16.2.1, CMake ≥ 4.5, Ninja, Git, pkg-config, SQLite и JsonCpp с заголовками,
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
Подробности о CLI, профилях сборки и CLion приведены
в [руководстве разработчика](docs/development.md).

Сервер использует именованные модули и три библиотеки из `libs/`.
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

`docs/openapi-operations.json` задаёт маршруты и статусы. Компоненты
схем генерируются из DTO и аннотаций. Для обновления статической копии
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

1. Создайте два публичных репозитория `flashcards-backend` и
   `flashcards-frontend`. Перенесите содержимое одноимённых каталогов в
   корни соответствующих репозиториев. В обоих репозиториях выберите
   **Settings → Pages → Build and deployment → Source → GitHub Actions**.
2. На Pull Request серверный workflow собирает проект и запускает CTest.
   После перехода изменений в `main` workflow запускает контейнер, проверяет
   сохранение набора при повторном запуске с тем же томом и публикует
   проверенный образ с тегами `latest` и SHA коммита. После этого
   публикуется Swagger UI. Права на запись пакета и Pages заданы только
   для использующих их задач.
3. После первой загрузки образа откройте настройки пакета `flashcards-backend`
   и установите видимость **Public**. Задайте фактическую ссылку на Swagger UI
   в поле **Website** backend-репозитория и ссылку на интерфейс в таком же
   поле frontend-репозитория. Проверьте загрузку GHCR без авторизации.
4. Запишите фактические URL и ссылку на успешный запуск Actions в отчёт.
   При стандартной конфигурации Pages пути заканчиваются на
   `/flashcards-backend/` и `/flashcards-frontend/`. Шаблон образа
   `ghcr.io/<owner>/flashcards-backend:latest` использует имя владельца в
   нижнем регистре.

Справка по настройке [GitHub Pages](https://docs.github.com/en/pages/getting-started-with-github-pages/configuring-a-publishing-source-for-your-github-pages-site) и [видимости GHCR](https://docs.github.com/en/packages/learn-github-packages/configuring-a-packages-access-control-and-visibility).

## Запуск для защиты

Подставьте фактическое имя владельца без угловых скобок. Укажите точный
origin обоих сайтов Pages, если они используют разные домены. Для
`https://owner.github.io/flashcards-frontend/` origin равен
`https://owner.github.io`.

```bash
export FLASHCARDS_OWNER=owner
export FLASHCARDS_PAGES_ORIGIN="https://${FLASHCARDS_OWNER}.github.io"
docker run --rm -p 127.0.0.1:8081:8080 \
  -v flashcards-data:/data \
  -e FLASHCARDS_CORS_ORIGINS="$FLASHCARDS_PAGES_ORIGIN" \
  "ghcr.io/${FLASHCARDS_OWNER}/flashcards-backend:latest"
```

Откройте опубликованный интерфейс. В поле «Адрес сервера» введите
`http://127.0.0.1:8081`, нажмите «Подключиться» и проверьте загрузку наборов.
Доступ к loopback может требовать отдельного
разрешения для сайта начиная с Chrome 142, Edge 143 и Firefox 153.
Проверьте загрузку наборов в каждом
целевом браузере с его обычными настройками. На результат также влияют
права сайта и сетевые политики. [Chrome](https://developer.chrome.com/blog/local-network-access) · [Edge](https://learn.microsoft.com/en-us/deployedge/ms-edge-local-network-access) · [Firefox](https://support.mozilla.org/en-US/kb/control-personal-device-local-network-permissions-firefox) · [Локальные ресурсы и mixed content](https://developer.mozilla.org/en-US/docs/Web/Security/Defenses/Mixed_content#loading_locally_delivered_mixed-resources)

Для подключения по HTTPS используйте доверенный локальный сертификат,
включающий `localhost` и `127.0.0.1` в SAN. Создайте сертификат
с помощью `mkcert` и запустите собранный сервер с такими настройками.

```bash
FLASHCARDS_PORT=8443 \
FLASHCARDS_CORS_ORIGINS="$FLASHCARDS_PAGES_ORIGIN" \
FLASHCARDS_TLS_CERT=/path/to/local-cert.pem \
FLASHCARDS_TLS_KEY=/path/to/local-key.pem \
./build/flashcards-server
```

В интерфейсе введите `https://localhost:8443`. Браузер должен доверять
сертификату. Храните закрытый ключ вне Git и каталога сайта.
