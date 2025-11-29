#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROTO_DEFAULT="${PROTO_DEFAULT:-frontend/proto/wink/v1/task.proto}"
CALL_DEFAULT="${CALL_DEFAULT:-wink.v1.TaskService.ParseDocument}"
DATA_DEFAULT="${DATA_DEFAULT:-devops/perf/payloads/parse-request.json}"
TARGET_DEFAULT="${TARGET_DEFAULT:-127.0.0.1:8080}"
METADATA_DEFAULT='{"content-type":"application/grpc"}'
USE_HOST_NETWORK_DEFAULT=false
if [[ "$(uname -s)" == "Linux" ]]; then
  USE_HOST_NETWORK_DEFAULT=true
fi

PROTO="${PROTO:-$PROTO_DEFAULT}"
CALL="${CALL:-$CALL_DEFAULT}"
DATA_FILE="${DATA_FILE:-$DATA_DEFAULT}"
TARGET="${TARGET:-$TARGET_DEFAULT}"
CONCURRENCY="${CONCURRENCY:-4}"
DURATION="${DURATION:-5m}"
RPS="${RPS:-0}"
METADATA="${METADATA:-$METADATA_DEFAULT}"
USE_HOST_NETWORK="${USE_HOST_NETWORK:-$USE_HOST_NETWORK_DEFAULT}"

if ! command -v docker >/dev/null 2>&1; then
  echo "docker is required to run ghz benchmark" >&2
  exit 1
fi

DOCKER_NETWORK_FLAG=()
if [[ "$USE_HOST_NETWORK" == "true" ]]; then
  DOCKER_NETWORK_FLAG=(--network host)
fi

docker run --rm \
  "${DOCKER_NETWORK_FLAG[@]}" \
  -v "$REPO_ROOT/..:/work" \
  -w /work \
  ghcr.io/bojand/ghz:latest \
  --insecure \
  --keepalive 0 \
  --proto "$PROTO" \
  --call "$CALL" \
  --data-file "$DATA_FILE" \
  --concurrency "$CONCURRENCY" \
  --duration "$DURATION" \
  --rps "$RPS" \
  --total 0 \
  --metadata "$METADATA" \
  "$TARGET"
