#!/usr/bin/env bash
set -euo pipefail

if ! command -v clang-format >/dev/null 2>&1; then
  echo "clang-format is not installed. Please install it (e.g. apt install clang-format) and retry." >&2
  exit 1
fi

ROOT_DIR=$(git rev-parse --show-toplevel)
cd "${ROOT_DIR}"

FILES=$(rg --files backend \
  --iglob '*.c' \
  --iglob '*.cc' \
  --iglob '*.cpp' \
  --iglob '*.cxx' \
  --iglob '*.h' \
  --iglob '*.hh' \
  --iglob '*.hpp' \
  --iglob '*.hxx')

if [[ -z "${FILES}" ]]; then
  echo "No C/C++ files found under backend/. Nothing to format."
  exit 0
fi

echo "${FILES}" | xargs -d '\n' clang-format -i
echo "clang-format completed."
