# Инфраструктура проекта

Каталог `devops` содержит единый `docker-compose.yml`, файлы переменных и конфиги сервисов. Всё, что нужно для запуска проекта, лежит здесь.

## Что лежит в каталоге
- `docker-compose.yml` — общий файл с frontend, backend, БД, хранилищем, прокси и профилем LLM.
- `dev.env` и `prod.env` — готовые значения переменных для разработки и прод-запуска; их можно использовать как есть или поменять пароли.
- `envoy/envoy.yaml` — конфиг Envoy.
- `postgres/pg_hba.conf` — настройки доступа к Postgres.

## Сервисы и порты
- `nginx` — единая внешняя точка входа `http://<host>:3000`:
  - `/` → фронтенд;
  - `/api/` → HTTP-прокси до Envoy/бекенда;
  - `/minio/api/` и `/minio/` → API и консоль MinIO.
- `frontend` — React-приложение, отдаётся только через nginx.
- `backend` — gRPC на `50051`, HTTP-доступ доступен через nginx по `/api/`.
- `postgres` — база на `5432`, данные лежат в томе `wink-postgres-data`.
- `minio` — файловое хранилище (доступно только через nginx или из внутренней сети).
- `minio-init` — одноразовый контейнер, создаёт и открывает бакет `documents`.
- `tika` — парсер документов на `9998`.
- `ml-service` — FastAPI с Qwen Image пайплайном, работает во внутренней сети и требует GPU.
- `envoy` — прокси: gRPC/web-трафик доступен по `127.0.0.1:8080`, панель — `http://localhost:9901`.
- `llm` — сервер SGLang (наружу `8001`), запускается через профиль `llm`, по умолчанию грузит `RefalMachine/RuadaptQwen3-4B-Instruct`.
- `backend` также открывает `/metrics` на `http://localhost:9102/metrics` для Prometheus.
- `valkey` (совместим с Redis) — очередь и кеш для фона (порт `6379`), используется parser-worker.
- `redis-exporter` — отдаёт метрики Redis в Prometheus (порт `9121`).
- `prometheus` — сбор метрик (`http://localhost:9090`), скретчит Envoy/Redis/worker.
- `grafana` — дашборды SLA (`http://localhost:3001`, логин/пароль `admin/admin` по умолчанию).

## Переменные окружения
Любой запуск выполняем из каталога `devops` и передаём нужный `.env` через `--env-file`. Ниже краткое описание переменных.

| Переменная | Что задаёт |
| --- | --- |
| `ENV_FILE` | Какой файл переменных подключает `docker-compose.yml`. |
| `APP_ENV` | Режим работы backend (например, `dev` или `prod`). |
| `GRPC_PORT` | Порт, на котором backend слушает gRPC. |
| `UPLOADS_DIR` | Путь внутри контейнера backend для временных файлов. |
| `DB_HOST` / `DB_PORT` | Адрес и порт Postgres, к которому подключается backend. |
| `DB_NAME` | Имя базы данных. |
| `DB_USER` / `DB_PASSWORD` | Логин и пароль для подключения backend к базе. |
| `DB_APPNAME` | Название, которое Postgres показывает для этого приложения. |
| `DB_POOL_SIZE` | Сколько подключений backend держит к базе одновременно. |
| `DATABASE_URL` | Полная строка подключения, если нужна целиком. |
| `POSTGRES_DB` / `POSTGRES_USER` / `POSTGRES_PASSWORD` | Параметры, которые использует контейнер Postgres на старте. |
| `PUBLIC_BASE_URL` | Базовый URL, который backend использует при генерации внешних ссылок (по умолчанию относительный `/`). |
| `MINIO_ROOT_USER` / `MINIO_ROOT_PASSWORD` | Учётные данные админа MinIO. |
| `MINIO_ENDPOINT` | URL MinIO, который использует backend. |
| `MINIO_PUBLIC_ENDPOINT` | Публичный адрес MinIO, попадающий в presigned URL и ссылки во фронтенде (относительный `/minio/api`). |
| `MINIO_SERVER_URL` / `MINIO_CONSOLE_URL` | Внешние ссылки на API и веб-интерфейс MinIO (по умолчанию `/minio/api` и `/minio/`). |
| `TIKA_URL` | Адрес сервиса Tika. |
| `LLM_BASE_URL` | URL SGLang-сервера, к которому обращается backend. |
| `LLM_MODEL` | Имя модели, которую запускает и обслуживает контейнер LLM. |
| `LLM_API_KEY` | Токен авторизации, если сервер требует `Authorization: Bearer ...`. |
| `LLM_COMPLETIONS_PATH` | HTTP-путь до совместимого Chat Completions эндпоинта. |
| `LLM_TIMEOUT_SECONDS` | Таймаут ожидания ответа от LLM (в секундах). |
| `LLM_TEMPERATURE` | Температура выборки, влияющая на вариативность ответа (0 делает ответы детерминированными). |
| `LLM_MAX_TOKENS` | Максимум токенов в ответе LLM; повышайте, если JSON обрезается. |
| `LLM_STORYBOARD_PROMPT_TEMPLATE_PATH` | Путь до Markdown-шаблона пользовательского промта для сториборда. По умолчанию `/resources/storyboard/prompt_template.md`. |
| `LLM_STORYBOARD_SYSTEM_PROMPT_PATH` | Путь до system prompt для сториборда. По умолчанию `/resources/storyboard/system_prompt.txt`. |
| `LLM_STORYBOARD_SCHEMA_PATH` | Путь до JSON-схемы structured output. По умолчанию `/resources/storyboard/structured_output_schema.json`. |
| `SGLANG_PORT` | Внутренний порт сервера SGLang (по умолчанию 8000). |
| `HF_HOME` | Папка, где контейнер LLM хранит кеш загруженных моделей. |
| `VITE_API_BASE_URL` | Базовый адрес API для фронтенда. |
| `ML_SERVICE_IMAGE` | Тег, под которым сохраняется собранный образ `ml-service` (по умолчанию `wink/ml-service:local`). |
| `ML_SERVICE_BASE_URL` | URL, по которому backend стучится в `ml-service`. |
| `REDIS_HOST` / `REDIS_PORT` | Где расположен Redis-совместимый Valkey, содержащий очередь `parse_jobs`. |
| `REDIS_PARSE_STREAM` | Имя Redis Stream для заданий парсинга. |
| `REDIS_CONSUMER_GROUP` | Consumer group, которую используют воркеры. |
| `PARSER_WORKER_THREADS` | Количество потоков воркера внутри backend. |
| `METRICS_PORT` | Порт HTTP `/metrics`, который скрапит Prometheus. |

## Как запустить
Полный набор сервисов для локальной разработки:
```bash
cd devops
docker compose --env-file ./dev.env up --build
```

Только backend с его зависимостями (БД, MinIO, Tika, Envoy):
```bash
cd devops
docker compose --env-file ./dev.env up backend postgres minio minio-init nginx tika envoy ml-service
```

Фронтенд без LLM:
```bash
cd devops
docker compose --env-file ./dev.env up frontend backend postgres minio minio-init nginx tika envoy ml-service
```

LLM включается отдельным профилем (нужен GPU):
```bash
cd devops
docker compose --env-file ./dev.env --profile llm up --build
```

> Все сервисы подключены к сети `wink_internal` с `internal: true`, поэтому они не имеют прямого выхода в интернет. Пользовательский
> трафик проходит через nginx (`http://<host>:3000`), остальные порты пробрасываются только при необходимости администрирования
> (Envoy 9901, Prometheus 9090, Grafana 3001 и т.д.).

Чтобы использовать другой набор значений, передайте `--env-file ./prod.env` или измените соответствующий `.env`.

## Остановка и очистка
```bash
docker compose down
docker compose down --volumes    # удалит данные Postgres и MinIO
```

## Нагрузочные тесты
Для проверки SLA используйте ghz-скрипт:

```bash
./devops/perf/run-ghz.sh TARGET=127.0.0.1:8080 CONCURRENCY=4 DURATION=10m
```

Файлы нагрузки лежат в `devops/perf/payloads`. Подробности — в `docs/perf-tests.md`.
