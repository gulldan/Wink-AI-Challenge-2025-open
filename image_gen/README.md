# Qwen Image Inference Server

Готовый к продакшену FastAPI сервис, предоставляющий HTTP эндпоинты для моделей
`Qwen/Qwen-Image` (генерация изображений из текста) и `Qwen/Qwen-Image-Edit-2509`
(редактирование изображений) с поддержкой LoRA для управления углом камеры. Сервис
разработан для одной NVIDIA H800 GPU и выполняет динамический оффлоадинг, так что
только одна модель активна на GPU в каждый момент времени.

## Возможности

- **Три эндпоинта**: `/generate` для генерации изображений из текста, `/edit` для редактирования/композитинга изображений,
  и `/angle` для изменения угла камеры с LoRA адаптером.
- **Предопределенные стили**: 15 уникальных художественных стилей, которые можно применять к промптам генерации
  через параметр `style`, включая киберпанк, фильм-нуар, вейпорвейв и другие.
- **Блокировка GPU** для гарантии того, что только один пайплайн активен на GPU, в то время как
  другой находится в памяти CPU.
- **Менеджер явного переноса CPU/GPU**, который детерминированно мигрирует
  пайплайны перед каждым запросом.
- **Управление LoRA адаптерами**: веса LoRA загружаются при старте, но применяются только когда
  необходимо, что позволяет бесшовно переключаться между режимами редактирования.
- Опциональное ускорение **cache-dit** через конфигурацию.
- Построен на **FastAPI** и обслуживается через **Granian** (один воркер).
- Docker образ на базе официального NVIDIA PyTorch контейнера.

## Структура проекта

```
.
├── Dockerfile
├── pyproject.toml
├── src/qwen_inference_server
│   ├── __init__.py
│   ├── api.py
│   ├── config.py
│   ├── pipelines.py
│   ├── schemas.py
│   └── styles.py
└── README.md
```

## Конфигурация

Сервис читает конфигурацию из файла `config.yaml` в корне проекта. Файл намеренно
компактный и документирует ключевые значения по умолчанию:

```yaml
runtime:
  gpu_device_id: 0
  default_active_model: generate
  switch_timeout_seconds: 120

model_paths:
  generate: Qwen/Qwen-Image
  edit: Qwen/Qwen-Image-Edit-2509

cache_dit:
  enabled: true

generate:
  width: 1024
  height: 1024
  num_inference_steps: 40
  true_cfg_scale: 4.0
  negative_prompt: " "

edit:
  width: null
  height: null
  num_inference_steps: 40
  true_cfg_scale: 4.0
  negative_prompt: " "
  lora:
    enabled: true
    model_id: "dx8152/Qwen-Edit-2509-Multiple-angles"
    weight_name: "镜头转换.safetensors"
    adapter_name: "angles"
    default_weight: 1.0
```

Для использования пользовательского файла конфигурации укажите переменную окружения `QWEN_CONFIG_FILE`
на альтернативный путь. Если переменная не установлена и `config.yaml` отсутствует, используются
встроенные значения по умолчанию.

## Запуск локально

Используйте [uv](https://docs.astral.sh/uv/) с Python 3.12 или новее для установки зависимостей и
запуска сервиса во время разработки:

```bash
uv sync
uv run granian --interface asgi --host 0.0.0.0 --port 8000 --workers 1 --log-config logging.json \
  qwen_inference_server.api:app
```

Установите кэш Hugging Face для повторного использования загруженных моделей между запусками:

```bash
export HF_HOME=/data/hf_cache
export HUGGINGFACE_HUB_CACHE=/data/hf_cache
```

### Требования к версии Diffusers

Специализированные классы `QwenImagePipeline` и `QwenImageEditPlusPipeline` требуют
`diffusers` версии 0.36.0 или новее. Зависимость закреплена соответственно, но если вы столкнетесь
с `ImportError: cannot import name 'QwenImageEditPlusPipeline'`, установите последний
снапшот напрямую из GitHub:

```bash
uv add --dev "diffusers@git+https://github.com/huggingface/diffusers@main"
uv sync
```

## HTTP API

### `POST /generate`

JSON тело запроса:

```jsonc
{
  "prompts": ["строка", "другая строка"],
  "num_images_per_prompt": 1,
  "negative_prompt": "опционально",
  "style": "anime_cyberpunk_neon",
  "width": 1024,
  "height": 1024,
  "num_inference_steps": 40,
  "true_cfg_scale": 4.0,
  "seed": 1234,
  "output_format": "base64",
  "return_metadata": true
}
```

Возвращает изображения в формате base64-encoded PNG и опциональные метаданные.

**Параметр style**: Опциональный параметр `style` применяет предопределенный художественный стиль к вашим промптам.
При указании промпт стиля автоматически добавляется к каждому пользовательскому промпту. Доступные стили включают:
- `anime_cyberpunk_neon` - Неон-аниме киберпанк
- `film_noir` - Фильм-нуар / нео-нуар
- `vaporwave_synthwave` - Вейпорвейв / синтвейв ретро
- `manga_halftone` - Комикс / манга с растром
- `doc_handheld` - Грязный документальный реализм / handheld
- `liminal_backrooms` - Liminal Backrooms office horror
- `analog_vhs_horror` - VHS analog horror kids show gone wrong
- `soviet_retrofuturism` - Советский ретрофутуризм / космическая пропаганда
- `medieval_marginalia_surreal` - Medieval marginalia fever dream
- `glitch_datamosh` - Glitch / datamosh reality break
- `ar_debug_hud` - AR dev-build с дебаг-HUD
- `soviet_blueprint_gost` - Техчертёж по ГОСТ (изометрия)
- `thermal_noir` - Thermal-Noir (FLIR детектив)
- `claymation_bts` - Клеймейшн со следами рук (BTS)
- `voynich_cryptogram` - Манускрипт Войнича: ботанический криптограм

Используйте эндпоинт `/styles` для получения полного списка с описаниями.

### `POST /edit`

Поля multipart form:

- `photo`: базовое изображение (обязательно)
- `refs`: опциональный список референсных изображений
- `prompt`: текстовый промпт (обязательно)
- `negative_prompt`: опциональный негативный промпт
- `num_images`: количество изображений для генерации (по умолчанию 1)
- `num_inference_steps`, `true_cfg_scale`, `seed`, `output_format`

Возвращает изображения в формате base64-encoded PNG и метаданные. Размер выходного изображения соответствует размеру входного
по умолчанию (когда `width` и `height` равны `null` в конфигурации).

### `POST /angle`

Поля multipart form:

- `photo`: базовое изображение (обязательно)
- `refs`: опциональный список референсных изображений
- `prompt`: опциональный текстовый промпт (если не указан, генерируется из числовых параметров)
- `rotate_deg`: поворот камеры в градусах (положительное = влево, отрицательное = вправо, по умолчанию 0)
- `move_forward`: движение камеры вперед (>5 = крупный план, >=1 = движение вперед, по умолчанию 0)
- `vertical_tilt`: вертикальный наклон камеры (<=-1 = вид сверху, >=1 = низкий угол, по умолчанию 0)
- `lora_weight`: вес LoRA адаптера (0.0-2.0, по умолчанию 1.0)
- `negative_prompt`: опциональный негативный промпт
- `num_images`: количество изображений для генерации (по умолчанию 1)
- `num_inference_steps`, `true_cfg_scale`, `seed`, `output_format`

Возвращает изображения в формате base64-encoded PNG и метаданные. Размер выходного изображения соответствует размеру входного
по умолчанию (когда `width` и `height` равны `null` в конфигурации).

**Промпты управления камерой**: Если `prompt` не указан, он автоматически генерируется
из числовых параметров. Примеры:
- `rotate_deg=90` → "Rotate the camera 90 degrees to the left."
- `move_forward=10` → "Turn the camera to a close-up."
- `vertical_tilt=-1` → "Turn the camera to a top-down view."

### `GET /styles`

Возвращает словарь всех доступных предопределенных стилей с их метками и текстом промпта.
Используйте этот эндпоинт для обнаружения доступных стилей для параметра `style` в `/generate`.

Пример ответа:
```json
{
  "styles": {
    "anime_cyberpunk_neon": {
      "label": "Неон-аниме киберпанк",
      "prompt": "anime cyberpunk, neon city at night, rain, strong rim light, cinematic lighting"
    },
    ...
  }
}
```

### `GET /health`

Простой эндпоинт готовности, указывающий, загружены ли пайплайны и какая
модель в данный момент активна.

## Docker

Предоставленный `Dockerfile` строится на базе официального NVIDIA PyTorch контейнера. Пример команд
сборки и запуска (на хосте должен быть установлен `nvidia-container-toolkit`):

```bash
docker build -t qwen-inference .
docker run --gpus all -p 8000:8000 \
  -e HF_HOME=/data/hf_cache \
  -e HUGGINGFACE_HUB_CACHE=/data/hf_cache \
  -v /local/cache:/data/hf_cache \
  qwen-inference \
  granian --interface asgi --host 0.0.0.0 --port 8000 --workers 1 \
  qwen_inference_server.api:app
```

Файл конфигурации по умолчанию встроен в образ по пути `/app/config.yaml`, и переменная окружения
`QWEN_CONFIG_FILE` устанавливается автоматически. Подключите пользовательскую конфигурацию,
если нужно переопределить значения по умолчанию.

## Примечания

- Сервис требует GPU с достаточным объемом VRAM (протестировано с NVIDIA H800 80 GB).
- `torch.compile` намеренно не используется; производительность опирается на интеграцию PyTorch 2.2 SDPA/FlashAttention и оптимизации diffusers.
- Ускорение `cache-dit` включено по умолчанию. Установите `cache_dit.enabled: false` в файле конфигурации, если нужно отключить его.
- **Управление LoRA**: Веса LoRA загружаются в память при старте, но не применяются к модели
  до получения запроса `/angle`. При переключении с `/angle` на `/edit` адаптер LoRA
  автоматически удаляется. Это позволяет эффективно использовать память GPU, поддерживая оба режима редактирования.
- Эндпоинт `/angle` использует адаптер LoRA `dx8152/Qwen-Edit-2509-Multiple-angles` для управления камерой.
  Адаптер автоматически загружается из Hugging Face при первом использовании.
