#!/usr/bin/env bash
# Build the complete trace-enabled simulator. This never starts a simulation.
set -euo pipefail
repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
build_dir="${SCARAB_BUILD_DIR:-${repo_dir}/src/build/lab4-submission}"
build_jobs="${SCARAB_BUILD_JOBS:-2}"
if [[ ! "$build_jobs" =~ ^[1-9][0-9]*$ ]]; then
  echo "SCARAB_BUILD_JOBS must be a positive integer" >&2
  exit 2
fi
export SCARAB_ENABLE_PT_MEMTRACE=1
git -C "$repo_dir" submodule update --init --recursive
revision="$(git -C "$repo_dir" rev-parse --short HEAD 2>/dev/null || printf 'scarab-lab4-final')"
printf '"%s"\n' "$revision" > "$repo_dir/src/gitrev"
cmake -S "$repo_dir/src" -B "$build_dir" \
  -DCMAKE_BUILD_TYPE=SCARABOPT -DSCARAB_ENABLE_LTO=OFF \
  -DCMAKE_C_COMPILER="${CC:-gcc}" -DCMAKE_CXX_COMPILER="${CXX:-g++}" \
  -DCMAKE_ASM_COMPILER="${SCARAB_ASM_COMPILER:-/usr/bin/as}"
cmake --build "$build_dir" --target scarab --parallel "$build_jobs"
printf '\nBuilt simulator: %s/scarab\n' "$build_dir"
