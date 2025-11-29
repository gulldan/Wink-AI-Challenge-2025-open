# Пользовательский сценарий, состояния и архитектура

Документ описывает рабочий сценарий пользователя, ключевые состояния интерфейса и высокоуровневую архитектуру решения.

## 1. User Story: от загрузки до экспорта

1. Пользователь открывает главную страницу (`/`) и выбирает файл сценария (PDF или DOCX). Фронтенд выполняет chunked-upload через UploadService и получает `task_id`.
2. После загрузки запускается парсинг: backend ставит задачу в очередь `parse_jobs`, ParserWorker выделяет сцены и сущности. UI отображает карточки задач и автоматически обновляет статус.
3. На странице проекта (`/project/:taskId`) пользователь видит список сцен. Для сцен без шотов доступна кнопка `Запросить раскадровку`, которая отправляет RPC `GenerateStoryboard`.
4. Когда шоты готовы, пользователь может выбрать сцену, перейти в `ScenePreview`, отметить интересующие шоты и запустить `RequestGeneration` для получения изображений.
5. В `ScenePreview` доступна галерея генераций, история job, комментарии и экспорт PDF/ZIP/PNG. Пользователь может перейти в Editor/Animator для правок и анимаций, а затем скачать итоговые материалы.

## 2. Диаграмма состояний UI

```mermaid
stateDiagram-v2
    [*] --> Uploading : Файл выбран
    Uploading --> Parsing : UploadService.finishUpload\nвернул task_id
    Parsing --> SceneReady : ParserWorker записал сцены
    SceneReady --> ShotLLM : Пользователь нажал "Запросить раскадровку"
    ShotLLM --> ShotsReady : StoryboardService сохранил шоты
    ShotsReady --> GeneratingImages : Нажата "Сгенерировать кадры"
    GeneratingImages --> ImagesReady : image_job_worker завершил job
    ImagesReady --> Exporting : Пользователь создал ExportJob
    Exporting --> ExportReady : export_job_worker выдал файл
    ImagesReady --> Editing : Переход в Editor/Animator
    ExportReady --> [*]
```

## 3. Архитектура решения

```mermaid
graph TD
    subgraph Browser
        UI[React + Vite]
    end

    subgraph Backend
        Envoy --> TaskService
        TaskService --> ParserWorker
        TaskService --> StoryboardService
        TaskService --> ImageJobWorker
        TaskService --> ExportJobWorker
    end

    UI <-- gRPC/Web --> Envoy
    ParserWorker -->|Tika| TikaServer
    StoryboardService -->|LLM| SGLang
    ImageJobWorker -->|REST| ImageGen
    ExportJobWorker -->|PDF/ZIP| MinIO
    TaskService --> Postgres
    ParserWorker --> MinIO
    ImageJobWorker --> MinIO
    ExportJobWorker --> MinIO
    TaskService --> Valkey[(Redis Streams)]
```

- **Postgres** хранит задачи, сцены, шоты, кадры, комментарии, экспортные job.
- **MinIO** используется для сценариев и изображений; все загрузки/скачивания идут через presigned URL.
- **Valkey/Redis** обслуживает очереди `parse_jobs`, `image_jobs`, `export_jobs`.
- **SGLang** выполняет LLM-вызовы для раскадровок и извлечения сущностей.
- **ImageGen** отвечает за sketch/color/final генерации; профили качества отдаются через `/profiles`.

