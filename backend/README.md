# Backend

## Локальный запуск

Вся инфраструктура, Docker Compose и конфиги вынесены в каталог `../devops`.

- Полный набор сервисов (frontend + backend + зависимости):
  ```bash
  cd devops
  docker compose --env-file ./dev.env up --build
  ```
- Только backend и его окружение:
  ```bash
  cd devops
  docker compose --env-file ./dev.env up backend postgres minio minio-init tika envoy
  ```

Список портов, переменных и файлов окружения описан в `../devops/README.md`.

## Потоки загрузки документов

### Вариант A — Presigned URL (рекомендован для фронта)
1. `GetPresignedUpload` (unary gRPC через Envoy).
2. Браузер делает `PUT` файла прямо в MinIO по выданному URL.
3. `IngestObject(bucket, key, mime, meta)` — триггерим разбор (парсинг) на бэке.
4. Бэк:
   - грузит из MinIO,
   - парсит (PDF/DOCX → текст, extr. метаданных),
   - пишет запись в БД (document, content, status, error),
   - (опционально) кладёт нормализованный текст в отдельный ключ S3.

Плюсы: большие файлы, возобновляемость средствами S3, не упираемся в ограничения gRPC-Web.

### Вариант B — Чанк-аплоад (через Envoy)
Контракты (пример):
- `rpc StartUpload(StartUploadRequest) returns (StartUploadResponse);`
- `rpc UploadChunk(UploadChunkRequest) returns (UploadChunkResponse);`
- `rpc FinishUpload(FinishUploadRequest) returns (FinishUploadResponse);`

Браузер режет файл на чанки `RECOMMENDED_CHUNK_SIZE` (напр., 2 МБ).
Бэк временно пишет в `UPLOADS_DIR`, по `Finish` перекладывает в MinIO и запускает парсинг.

Плюсы: нет отдельного шага presigned. Минусы: свои ретраи/идемпотентность/контроль offset.

## Envoy

- Листенер `:8080` с фильтрами `grpc_web`, `cors`, `router`.
- Кластер `wink_backend` → `backend:50051`, HTTP/2.
- CORS уже разрешён (`Origin: http://localhost:3000` и т.п. — см. конфиг).

Конфигурация лежит в `../devops/envoy/envoy.yaml`.

Проверки:
```bash
curl -s http://localhost:9901/server_info | jq .
curl -s http://localhost:9901/clusters | sed -n '1,120p'
```

## Storyboard LLM integration

Бэкенд обращается к SGLang (или любому другому OpenAI-совместимому) серверу и запрашивает **structured output** с подробным планом шотов.

### Оптимизация промптов для Qwen3

Для снижения расхода токенов и обеспечения строго структурированного JSON-вывода в промпты добавлена команда `/nothink`, которая отключает reasoning-токены модели Qwen3. Также используется параметр `response_format` в запросах к LLM для явного указания структурированного формата ответа.

Шаблоны промптов находятся в:
- `backend/resources/storyboard/system_prompt.txt` — системный промпт для генерации раскадровки
- `backend/resources/storyboard/prompt_template.md` — шаблон пользовательского промпта
- `backend/resources/storyboard/entity_extraction_system_prompt.txt` — системный промпт для извлечения сущностей
- `backend/resources/storyboard/entity_extraction_prompt_template.md` — шаблон промпта для извлечения сущностей

gRPC ручка `GenerateStoryboard(GenerateStoryboardRequest) -> GenerateStoryboardReply` в `wink.v1.TaskService` принимает текст сцены и опциональные подсказки. В ответе — использованный prompt, «сырое» тело structured output и массив `storyboard_json[]`, в котором лежит один JSON-план вида:

```json
{
  "scene_ref": {
    "id": "scene_v1",
    "prompt": "...",
    "image_id": "img_scene_v1"
  },
  "characters": [
    {
      "id": "char_1",
      "name": "...",
      "prompt": "...",
      "image_id": "img_char_1"
    }
  ],
  "shots": [
    {
      "shot_id": "sh_01",
      "final_image_id": "img_sh_01",
      "steps": [
        {
          "main_image_id": "img_scene_v1",
          "aux_image_id": "img_char_1",
          "prompt": "...",
          "result_image_id": "img_sh_01_s1"
        }
      ]
    }
  ]
}
```

Если модель вернёт невалидный structured output (не объект, отсутствуют обязательные поля, пустой список `shots` и т.п.), сервис ответит ошибкой gRPC `INTERNAL` с пояснением.

Поля запроса:

- `scene_text` — сырой текст сцены (обязателен, если не передан `scene_id`).
- `scene_id` — идентификатор сцены в БД; если указан, backend подтягивает сохранённых персонажей, локации, реквизит и атмосферу, даже если они не пришли в запросе.
- `characters[]`, `locations[]`, `props[]`, `tone`, `visual_style`, `time_of_day` — опциональные переопределения сущностей сцены, которые попадут в LLM-промт.
- `persist_entities` вместе с `updated_by` — если переданы и есть хотя бы одно переопределение, backend обновит запись `scenes` и историю аудита перед генерацией и сформирует промт уже по очищенным данным из БД.

Даже без переопределений сервис использует актуальные значения из базы, поэтому модель всегда получает тот же контекст, что и фронтенд.

Переменные окружения для настройки клиента:

| Переменная | По умолчанию | Описание |
|------------|--------------|----------|
| `LLM_BASE_URL` | `http://llm:8000` | URL запущенного SGLang/OpenAI-совместимого сервера. |
| `LLM_MODEL` | `RefalMachine/RuadaptQwen3-4B-Instruct` | Имя модели для запроса. |
| `LLM_API_KEY` | — | Опционально, добавляется в `Authorization: Bearer ...`. |
| `LLM_COMPLETIONS_PATH` | `/v1/chat/completions` | Путь до chat-completions совместимого эндпоинта. |
| `LLM_TIMEOUT_SECONDS` | `60` | Таймаут HTTP-запроса. |
| `LLM_TEMPERATURE` | `0` | Температура выборки (0 даёт детерминированные ответы). |
| `LLM_MAX_TOKENS` | `2048` | Лимит токенов в ответе модели; увеличивайте, если JSON обрезается. |
| `LLM_STORYBOARD_PROMPT_TEMPLATE_PATH` | `/resources/storyboard/prompt_template.md` | Путь до Markdown-шаблона пользовательского промта для сториборда. |
| `LLM_STORYBOARD_SYSTEM_PROMPT_PATH` | `/resources/storyboard/system_prompt.txt` | Путь до system prompt для сториборда. |
| `LLM_STORYBOARD_SCHEMA_PATH` | `/resources/storyboard/structured_output_schema.json` | Путь до JSON-схемы structured output. |

Температура уже выставлена в `0` в `devops/dev.env` и `devops/prod.env`, поэтому при одинаковых запросах ответы будут повторяемыми.

Все значения задаются через `devops/dev.env` или `devops/prod.env`, так что при необходимости меняем их без правок кода.

Шаблоны и схема лежат в каталоге `resources/storyboard`. Backend читает содержимое файлов при запуске, поэтому достаточно обновить их и перезапустить сервис, перекомпиляция не требуется.

## Проверки стиля и качества кода

В каталоге `backend/scripts` есть помощники для форматирования и статического анализа кода.

### Установка инструментов (Arch Linux)

```bash
# Основные инструменты
sudo pacman -S clang clang-tools-extra cppcheck

# Include What You Use (только из AUR)
# Для clang 21+ рекомендуется git версия:
paru -S include-what-you-use-git

# Или стабильная версия (может не работать с новыми версиями clang):
# paru -S include-what-you-use
```

### Инструменты

Проект использует **Google C++ Style Guide** — отраслевой стандарт, используемый в Google, Chromium, и многих других крупных проектах.

#### 1. Форматирование (clang-format)

```bash
backend/scripts/format.sh
```

Скрипт применяет правила из `backend/.clang-format` (основан на Google C++ Style Guide) ко всем `.c/.cpp/.h/.hpp` файлам.

#### 2. Статический анализ (clang-tidy)

```bash
# Сначала сгенерируйте compile_commands.json
cmake -S backend -B backend/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build backend/build

# Затем запустите линтер
backend/scripts/lint.sh backend/build
```

Линтер читает настройки из `backend/.clang-tidy`. Путь к build-директории можно передать первым аргументом; по умолчанию используется `backend/build`.

**Примечание:** Начиная с обновления CMakeLists.txt, `compile_commands.json` генерируется автоматически при конфигурации проекта.

#### 3. Оптимизация include'ов (Include What You Use)

```bash
# Убедитесь, что compile_commands.json сгенерирован
cmake -S backend -B backend/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build backend/build

# Запустите IWYU
backend/scripts/iwyu.sh backend/build
```

IWYU анализирует директивы `#include` и предлагает:
- Удалить неиспользуемые заголовки (ускоряет компиляцию)
- Добавить недостающие заголовки (исправляет неявные зависимости)
- Исправить дубликаты include'ов

Конфигурация находится в `backend/.iwyu.imp` (минимальная стандартная конфигурация для protobuf/gRPC).

**Автоматическое исправление (используйте с осторожностью!):**
```bash
include-what-you-use -p backend/build --fix <file.cpp>
```

#### 4. Дополнительный статический анализ (cppcheck)

```bash
# Базовый запуск
backend/scripts/cppcheck.sh backend/build

# С выводом в XML (для CI/CD)
backend/scripts/cppcheck.sh backend/build xml report.xml

# С выводом в JSON
backend/scripts/cppcheck.sh backend/build json report.json
```

cppcheck находит ошибки, которые компилятор может не показать:
- Утечки памяти
- Неинициализированные переменные
- Выход за границы массивов
- Проблемы с указателями (nullptr, use-after-free)
- Логические ошибки
- Проблемы с производительностью

### Рекомендуемый workflow

```bash
# 1. Форматирование
backend/scripts/format.sh

# 2. Проверка include'ов
backend/scripts/iwyu.sh backend/build

# 3. Статический анализ (clang-tidy)
backend/scripts/lint.sh backend/build

# 4. Дополнительная проверка (cppcheck)
backend/scripts/cppcheck.sh backend/build
```
## Фоновые воркеры и очереди

### Parser worker

- `TaskService.ParseDocument` ставит задания на парсинг в Redis Stream `parse_jobs`, а не выполняет разбор синхронно.
- Внутри backend-процесса работают `PARSER_WORKER_THREADS` фонов, которые читают стрим, запускают `ParserWorkflow` и по готовности обновляют Postgres.
- `/metrics` доступен на `METRICS_PORT` (9102 по умолчанию) и отдаёт counters `parser_jobs_*`, `parser_queue_depth_current`, `parser_jobs_inflight`. Prometheus в docker-compose уже скрапит этот эндпоинт.
- Настроить адрес Redis и размеры стрима можно переменными `REDIS_HOST`, `REDIS_PORT`, `REDIS_PARSE_STREAM`, `REDIS_CONSUMER_GROUP`.

### Image generation worker

- `TaskService.RequestGeneration` ставит задания на генерацию изображений в Redis Stream `image_jobs`.
- Воркеры (`IMAGE_WORKER_THREADS`) читают стрим, формируют промпты на основе шотов, вызывают ML-сервис `image_gen` и сохраняют результаты в MinIO.
- Поддерживаются профили качества (`sketch`, `color`, `final`) с параметрами из `image_gen/config.yaml` (разрешение, шаги, CFG).
- Доступные стили и профили качества получаются через `MLServiceClient::ListProfiles()` из endpoint `/profiles` сервиса `image_gen`.
- Переменные окружения: `REDIS_IMAGE_STREAM`, `REDIS_IMAGE_CONSUMER_GROUP`, `IMAGE_WORKER_THREADS`.

### Export worker

- `TaskService.CreateExportJob` ставит задания на экспорт в Redis Stream `export_jobs`.
- Воркеры (`EXPORT_WORKER_THREADS`) генерируют PDF/ZIP/PNG bundle, включая комментарии к кадрам и метаданные.
- Поддерживаются форматы: PDF (с комментариями), ZIP (manifest.json), PNG bundle (с изображениями).
- Переменные окружения: `REDIS_EXPORT_STREAM`, `REDIS_EXPORT_CONSUMER_GROUP`, `EXPORT_WORKER_THREADS`, `MAX_ACTIVE_EXPORTS`, `EXPORT_TTL_SECONDS`.

## Работа с БД

В текущей схеме таблицы `tasks` отсутствует поле `created_at`, поэтому запросы вида `select * from tasks order by created_at desc` завершаются ошибкой. Для быстрой проверки очереди задач используйте:

```sql
select id, filename, status from tasks order by id desc limit 20;
```

Опциональная миграция `backend/migrations/001_add_task_timestamps.sql` добавляет поля `created_at` / `updated_at` и триггер для автоматического обновления метки времени.

## API для генерации изображений

### RequestGeneration

RPC `RequestGeneration` принимает:
- `task_id`, `scene_id` — идентификаторы задачи и сцены
- `quality` — уровень качества (`QUALITY_BAD`, `QUALITY_OK`, `QUALITY_GREAT`)
- `style` — художественный стиль (опционально, берётся из сцены или используется дефолтный)
- `shot_ids` — список ID шотов для генерации (пусто = все шоты сцены)
- `regenerate_existing` — флаг перегенерации существующих кадров

Запрос создаёт job в БД, ставит задание в очередь `image_jobs` и возвращает placeholder `Generation` с `job_id`.

### ListImageStyles

RPC `ListImageStyles` возвращает:
- `styles[]` — список доступных художественных стилей с `id`, `label`, `prompt`
- `quality_profiles[]` — список профилей качества с `id`, `label`, `description`, `width`, `height`, `num_inference_steps`, `true_cfg_scale`

Данные получаются из сервиса `image_gen` через endpoint `/profiles`.

## API для комментариев к кадрам

- `ListFrameComments(frame_id)` — получить все комментарии к кадру
- `CreateFrameComment(frame_id, author, text)` — создать комментарий
- `DeleteFrameComment(comment_id)` — удалить комментарий

Комментарии хранятся в таблице `frame_comments` и включаются в экспорт (первые 3 в PDF, все в ZIP/PNG manifest).

## API для экспорта

- `CreateExportJob(task_id, scene_id, format, scope, quality, frame_ids[], ttl_seconds)` — создать задание на экспорт
- `GetExportJob(job_id)` — получить статус экспорта
- `ListExportJobs(task_id, scene_id)` — список экспортов для задачи/сцены
- `DownloadExport(job_id)` — получить presigned URL для скачивания

Форматы экспорта:
- `EXPORT_FORMAT_PDF` — PDF с текстом и комментариями
- `EXPORT_FORMAT_ZIP` — ZIP с manifest.json
- `EXPORT_FORMAT_PNG_BUNDLE` — ZIP с manifest.json и PNG-изображениями кадров

Области экспорта:
- `EXPORT_SCOPE_TASK` — все сцены задачи
- `EXPORT_SCOPE_SCENE` — одна сцена
- `EXPORT_SCOPE_SELECTED_FRAMES` — выбранные кадры
