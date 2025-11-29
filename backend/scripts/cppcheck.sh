#!/usr/bin/env bash
set -euo pipefail

# Cppcheck script for static analysis
# Finds bugs, memory leaks, and other issues that compilers might miss

if ! command -v cppcheck >/dev/null 2>&1; then
  cat >&2 <<EOF
cppcheck is not installed.

For Arch Linux, install it with:
  sudo pacman -S cppcheck

Then retry.
EOF
  exit 1
fi

ROOT_DIR=$(git rev-parse --show-toplevel)
cd "${ROOT_DIR}"

BUILD_DIR="${1:-${ROOT_DIR}/backend/build}"
COMPILE_DB="${BUILD_DIR}/compile_commands.json"

# Output options
OUTPUT_FORMAT="${2:-text}"  # text, xml, json
OUTPUT_FILE="${3:-}"

CPPCHECK_ARGS=(
  "--enable=all"
  "--suppress=missingIncludeSystem"  # Suppress warnings about system headers
  "--suppress=unusedFunction"         # Can be noisy in header files
  "--inline-suppr"                    # Allow inline suppressions
  "--force"                            # Check all configurations
  "--quiet"                            # Don't print progress
  "--error-exitcode=1"                 # Exit with error code if issues found
  "--std=c++20"                        # Use C++20 standard
)

# Use compile_commands.json if available
if [[ -f "${COMPILE_DB}" ]]; then
  CPPCHECK_ARGS+=("--project=${COMPILE_DB}")
  echo "Using compile_commands.json from ${BUILD_DIR}"
else
  # Fallback: check directories manually
  echo "compile_commands.json not found, checking directories directly..."
  CPPCHECK_ARGS+=(
    "-I${ROOT_DIR}/backend/src"
    "-I${ROOT_DIR}/backend/grpc"
    "-I${ROOT_DIR}/backend/minio"
    "-I${ROOT_DIR}/backend/build/generated"
    "${ROOT_DIR}/backend/src"
    "${ROOT_DIR}/backend/grpc"
    "${ROOT_DIR}/backend/minio"
  )
fi

# Set output format
case "${OUTPUT_FORMAT}" in
  xml)
    CPPCHECK_ARGS+=("--xml" "--xml-version=2")
    if [[ -n "${OUTPUT_FILE}" ]]; then
      CPPCHECK_ARGS+=("--output-file=${OUTPUT_FILE}")
    fi
    ;;
  json)
    CPPCHECK_ARGS+=("--output-format=json")
    if [[ -n "${OUTPUT_FILE}" ]]; then
      CPPCHECK_ARGS+=("--output-file=${OUTPUT_FILE}")
    fi
    ;;
  text|*)
    # Default text output
    ;;
esac

echo "Running cppcheck..."
echo ""

# Run cppcheck
if cppcheck "${CPPCHECK_ARGS[@]}"; then
  echo ""
  echo "✓ cppcheck completed successfully"
  exit 0
else
  echo ""
  echo "✗ cppcheck found issues (see output above)"
  exit 1
fi

