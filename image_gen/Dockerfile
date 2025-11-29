FROM nvcr.io/nvidia/pytorch:25.02-py3

ENV PYTHONUNBUFFERED=1 \
    PIP_NO_CACHE_DIR=1 \
    HF_HOME=/data/hf_cache \
    HUGGINGFACE_HUB_CACHE=/data/hf_cache

WORKDIR /app

# Устанавливаем только curl для uv
RUN apt-get update && apt-get install -y --no-install-recommends \
    curl \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

RUN mkdir -p /data/hf_cache

# Устанавливаем uv
RUN curl -LsSf https://astral.sh/uv/install.sh | sh
ENV PATH="/root/.local/bin:$PATH"

ENV UV_PROJECT_ENVIRONMENT=/opt/venv

# Используем системный Python из базового образа (nvcr.io/nvidia/pytorch уже содержит Python)
RUN uv venv "$UV_PROJECT_ENVIRONMENT"
ENV VIRTUAL_ENV="$UV_PROJECT_ENVIRONMENT"
ENV PATH="$VIRTUAL_ENV/bin:$PATH"

# Копируем файлы зависимостей первыми для лучшего кэширования
COPY pyproject.toml uv.lock ./
COPY config.yaml logging.json ./

# Устанавливаем зависимости с использованием lock-файла для детерминированности
RUN uv sync --frozen --no-dev

# Копируем код приложения после установки зависимостей
COPY src ./src
COPY README.md ./

ENV QWEN_CONFIG_FILE=/app/config.yaml

EXPOSE 8000

CMD ["uv", "run", "granian", "--interface", "asgi", "--host", "0.0.0.0", "--port", "8000", "--workers", "1", "--log-config", "logging.json", "qwen_inference_server.api:app"]