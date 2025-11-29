# System architecture

Документ раскрывает внутреннее устройство решения: сервисы, очереди, RPC и хранилища.

## 1. Компоненты

| Сервис | Назначение | Технологии |
| --- | --- | --- |
| **Frontend** | React + Bun, работает через Envoy. Загружает сценарии, управляет сценами, шотами, генерациями, экспортом. | React 18, Tailwind, TanStack Query |
| **TaskService** | gRPC API, принимает все запросы UI, оркестрирует очереди и обращается к БД. | C++ (grpc, protobuf) |
| **ParserWorker** | Читает `parse_jobs`, запускает Tika, извлекает сущности и сохраняет сцены. | C++, Apache Tika |
| **StoryboardService** | Формирует промпты и вызывает Qwen3 (через SGLang) для генерации текстовых шотов. | C++, HTTP клиент |
| **ImageJobWorker** | Читает `image_jobs`, обращается к локальному `image_gen`, сохраняет PNG и кадры. | C++, REST |
| **ExportJobWorker** | Собирает PDF/ZIP/PNG bundle, включает комментарии и метаданные. | C++, PDF/ZIP builder |
| **Envoy** | Прокси для фронтенда и gRPC. | Envoy Proxy |
| **Postgres** | Хранит задачи, сцены, шоты, кадры, комментарии, экспортные job. | PostgreSQL 17 |
| **MinIO** | Хранилище сценариев и изображений. | MinIO |
| **Valkey (Redis)** | Очереди `parse_jobs`, `image_jobs`, `export_jobs`, хранит прогресс. | valkey/Redis Streams |
| **SGLang** | Обёртка над Qwen3, обслуживает генерацию шотов. | Qwen3 14B awq |
| **image_gen** | Локальный генератор изображений (sketch/color/final). | qwen-image/edit |

## 2. Поток данных

```
Frontend -> UploadService -> MinIO
Frontend -> TaskService.ParseDocument -> Redis(parse_jobs)
ParserWorker -> Tika -> EntityExtraction -> Postgres
Frontend -> TaskService.GenerateStoryboard -> SGLang -> Postgres
Frontend -> TaskService.RequestGeneration -> Redis(image_jobs)
ImageJobWorker -> image_gen -> MinIO -> Postgres
Frontend -> TaskService.CreateExportJob -> Redis(export_jobs)
ExportJobWorker -> PDF/ZIP -> MinIO -> Postgres
```

Все уведомления обрабатываются через таблицу `jobs` и RPC `ListJobs`/`GetJob`.

## 3. Очереди и статусы

| Очередь | Поля сообщения | Статусы job |
| --- | --- | --- |
| `parse_jobs` | `task_id`, `bucket`, `key`, `page_estimate`, `deadline_at` | `QUEUED → RUNNING → PARSED` |
| `image_jobs` | `job_id`, `task_id`, `scene_id`, `shot_ids`, `quality`, `style`, параметры профиля | `PENDING → RUNNING → SUCCEEDED/FAILED` |
| `export_jobs` | `job_id`, `task_id`, `scene_id`, `format`, `scope`, `quality`, `frame_ids[]` | `PENDING → RUNNING → SUCCEEDED/FAILED/EXPIRED` |

Consumer groups позволяют добавлять воркеры горизонтально. Метрики публикуются через `/metrics` backend-а и Redis Exporter.

## 4. RPC и сервисы

### UploadService
`StartUpload`, `UploadChunk`, `FinishUpload`, `AbortUpload`, `Health`.

### TaskService (основные группы)
- Ингест: `ParseDocument`, `ListTasks`, `GetTask`, `ListScenes`, `GetSceneProcessingStatus`.
- Шоты: `GenerateStoryboard`, `BatchUpdateShots`, `ListSceneAudit`, `ListShotAudit`, `SelectScene`.
- Генерации: `RequestGeneration`, `ListImageStyles`, `GetGenerations`, `ListFrames`, `DownloadFrame`.
- Правки: `EditFrame`, `AnimateFrame`, `ListFrameJobs`, `ListFrameJobEvents`.
- Комментарии: `ListFrameComments`, `CreateFrameComment`, `DeleteFrameComment`.
- Экспорт: `CreateExportJob`, `ListExportJobs`, `GetExportJob`, `DownloadExport`.
- Мониторинг: `ListJobs`, `GetJob`.

Неиспользуемые RPC (`RateQuality`, `CreateFrame`, `InsertIntermediateFrame`, `UpdateFrameMeta`, `ExportTask`, `DeleteTask`) зарезервированы для будущих функций.

## 5. Хранилища и схемы

- **Postgres**: ключевые таблицы `tasks`, `scenes`, `shots`, `generations`, `frames`, `frame_comments`, `jobs`, `export_jobs`.
- **MinIO**: бакеты `storyboards` (сценарии), `generations` (PNG), `exports` (PDF/ZIP/PNG). Доступ выдаётся через presigned URL.
- **Redis**: кроме очередей хранит прогресс (`parse_progress:{task_id}`) и используется для Notification Center.

## 6. Мониторинг и SLA

- Prometheus собирает `/metrics` backend-а, Envoy и Redis Exporter.
- Основные метрики: `parser_job_duration_seconds`, `parser_queue_depth_current`, `image_job_duration_seconds`, `export_job_duration_seconds`, `jobs_current_by_type`.
- Grafana дашборды: Parser SLA, Image Jobs, Export Jobs, System Status.

## 7. Безопасность и офлайн-режим

- Все сервисы запускаются внутри docker compose без исходящего доступа к внешним API.
- MinIO использует приватные бакеты; скачивания осуществляются через presigned URL с TTL.
- Envoy фильтрует внешние запросы, доступ к портам ограничен настройками compose-профиля `llm`.

Документ обновляется по мере изменения архитектуры. Ссылки на диаграммы и пользовательские сценарии указаны в `README.md` и `docs/user-flow.md`.
