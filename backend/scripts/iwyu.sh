#!/usr/bin/env bash
set -euo pipefail

# Include What You Use (IWYU) script for C++ code analysis
# Analyzes and suggests fixes for #include directives

if ! command -v include-what-you-use >/dev/null 2>&1; then
  cat >&2 <<EOF
include-what-you-use is not installed.

For Arch Linux, install it from AUR:

Option 1 (recommended for clang 21+):
  paru -S include-what-you-use-git

Option 2 (stable version, may not work with clang 21+):
  paru -S include-what-you-use

If you have network issues, try:
  1. Check your internet connection
  2. Clear paru cache: rm -rf ~/.cache/paru
  3. Retry installation

Or build from source:
  git clone https://github.com/include-what-you-use/include-what-you-use.git
  cd include-what-you-use
  git checkout clang_21
  mkdir build && cd build
  cmake .. -DCMAKE_PREFIX_PATH=/usr/lib/llvm-21
  make
  sudo make install

Then retry this script.
EOF
  exit 1
fi

ROOT_DIR=$(git rev-parse --show-toplevel)
cd "${ROOT_DIR}"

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

# Check if .iwyu.imp exists
IWYU_IMP="${ROOT_DIR}/backend/.iwyu.imp"
IWYU_ARGS=()

if [[ -f "${IWYU_IMP}" ]]; then
  IWYU_ARGS+=("-Xiwyu" "--mapping_file=${IWYU_IMP}")
fi

# Get list of C++ source files
FILES=$(rg --files backend \
  --iglob '*.cpp' \
  --iglob '*.cc' \
  --iglob '*.cxx' \
  --iglob '*.c')

if [[ -z "${FILES}" ]]; then
  echo "No C/C++ source files found under backend/. Nothing to analyze."
  exit 0
fi

# Count files for progress
TOTAL=$(echo "${FILES}" | wc -l)
CURRENT=0

echo "Running IWYU on ${TOTAL} files..."
echo ""

ERRORS=0
WARNINGS=0

while IFS= read -r file; do
  CURRENT=$((CURRENT + 1))
  echo "[${CURRENT}/${TOTAL}] Analyzing: ${file}"
  
  # Run IWYU with compile commands
  if include-what-you-use \
    -p "${BUILD_DIR}" \
    "${IWYU_ARGS[@]}" \
    "${file}" 2>&1 | tee /tmp/iwyu_output.txt; then
    # Check if there are suggestions
    if grep -q "has correct #includes/fwd-decls" /tmp/iwyu_output.txt; then
      echo "  ✓ OK"
    elif grep -q "should add" /tmp/iwyu_output.txt || grep -q "should remove" /tmp/iwyu_output.txt; then
      echo "  ⚠ Suggestions found (see output above)"
      WARNINGS=$((WARNINGS + 1))
    fi
  else
    echo "  ✗ Error analyzing file"
    ERRORS=$((ERRORS + 1))
  fi
  echo ""
done <<< "${FILES}"

echo "IWYU analysis completed."
echo "Files analyzed: ${TOTAL}"
echo "Files with suggestions: ${WARNINGS}"
echo "Errors: ${ERRORS}"

if [[ ${WARNINGS} -gt 0 ]]; then
  echo ""
  echo "To automatically fix includes (use with caution!):"
  echo "  include-what-you-use -p ${BUILD_DIR} ${IWYU_ARGS[*]} --fix <file>"
  exit 1
fi

if [[ ${ERRORS} -gt 0 ]]; then
  exit 1
fi

exit 0

