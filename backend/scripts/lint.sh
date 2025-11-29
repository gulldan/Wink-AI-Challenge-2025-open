#!/usr/bin/env bash
set -euo pipefail

if ! command -v run-clang-tidy >/dev/null 2>&1; then
  echo "run-clang-tidy (from clang-tools) is not installed. Install clang-tidy to continue." >&2
  exit 1
fi

ROOT_DIR=$(git rev-parse --show-toplevel)
BUILD_DIR="${1:-${ROOT_DIR}/backend/build}"
COMPILE_DB="${BUILD_DIR}/compile_commands.json"

if [[ ! -f "${COMPILE_DB}" ]]; then
  cat >&2 <<EOF
compile_commands.json not found at ${COMPILE_DB}
Generate it by configuring the backend with:
  cmake -S backend -B backend/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
and rebuilding once.
EOF
  exit 1
fi

run-clang-tidy -j"$(nproc)" -p "${BUILD_DIR}" backend/src backend/grpc backend/minio

