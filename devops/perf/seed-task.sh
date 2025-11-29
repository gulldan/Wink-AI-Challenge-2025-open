#!/usr/bin/env bash
set -euo pipefail

DEVOPS_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REPO_ROOT="$(cd "$DEVOPS_ROOT/.." && pwd)"

ENV_FILE="${ENV_FILE:-$DEVOPS_ROOT/dev.env}"
if [[ -f "$ENV_FILE" ]]; then
  # shellcheck disable=SC1090
  source "$ENV_FILE"
fi

TASK_ID="${TASK_ID:-task-perf}"
TARGET_FILENAME="${TARGET_FILENAME:-perf.pdf}"
SOURCE_FILE="${SOURCE_FILE:-$REPO_ROOT/backend/dataset/test_data/_ 1 СЕРИЯ_.pdf}"
CONTENT_TYPE="${CONTENT_TYPE:-application/pdf}"

MINIO_CONTAINER="${MINIO_CONTAINER:-wink-minio}"
POSTGRES_CONTAINER="${POSTGRES_CONTAINER:-wink-postgres}"
MINIO_ALIAS="${MINIO_ALIAS:-perf-local}"
MINIO_HOST_URL="${MINIO_HOST_URL:-http://localhost:9000}"
MINIO_INTERNAL_URL="${MINIO_INTERNAL_URL:-http://minio:9000}"
MINIO_BUCKET="${MINIO_BUCKET:-documents}"
MINIO_USER="${MINIO_ROOT_USER:-kvadriceps}"
MINIO_PASSWORD="${MINIO_ROOT_PASSWORD:-kvadriceps}"
DB_USER="${DB_USER:-kvadriceps}"
DB_NAME="${DB_NAME:-wink}"

if [[ ! -f "$SOURCE_FILE" ]]; then
  echo "Source file not found: $SOURCE_FILE" >&2
  exit 1
fi

if ! command -v docker >/dev/null 2>&1; then
  echo "docker is required to seed tasks" >&2
  exit 1
fi

TMP_PATH="/tmp/${TASK_ID}-${TARGET_FILENAME}"
echo "Copying $SOURCE_FILE to $MINIO_CONTAINER:$TMP_PATH"
docker cp "$SOURCE_FILE" "$MINIO_CONTAINER:$TMP_PATH" >/dev/null

echo "Uploading object to bucket $MINIO_BUCKET/$TASK_ID/"
docker exec "$MINIO_CONTAINER" sh -c "mc alias set $MINIO_ALIAS $MINIO_HOST_URL $MINIO_USER $MINIO_PASSWORD >/dev/null && mc cp $TMP_PATH $MINIO_ALIAS/$MINIO_BUCKET/$TASK_ID/$TARGET_FILENAME >/dev/null && rm -f $TMP_PATH"

OBJECT_KEY="$TASK_ID/$TARGET_FILENAME"
SOURCE_URL="$MINIO_INTERNAL_URL/$MINIO_BUCKET/$OBJECT_KEY"
SQL=$(cat <<EOF
insert into tasks (id, filename, content_type, source_url, status)
values ('$TASK_ID', '$TARGET_FILENAME', '$CONTENT_TYPE', '$SOURCE_URL', 1)
on conflict (id) do update
  set filename = excluded.filename,
      content_type = excluded.content_type,
      source_url = excluded.source_url,
      status = excluded.status;
EOF
)

echo "Upserting task record $TASK_ID"
docker exec "$POSTGRES_CONTAINER" psql -U "$DB_USER" -d "$DB_NAME" -c "$SQL" >/dev/null
echo "Seed complete. Task $TASK_ID now points to s3://$MINIO_BUCKET/$OBJECT_KEY"
