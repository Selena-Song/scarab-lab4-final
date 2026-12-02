#!/usr/bin/env bash
# Run one caller-supplied trace with the frozen H_CONF2 configuration.
set -euo pipefail
repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
if (( $# != 2 )); then
  echo "Usage: $0 TRACE_PATH OUTPUT_DIRECTORY" >&2
  exit 2
fi
trace_path="$(realpath -- "$1")"
if [[ ! -e "$trace_path" ]]; then
  echo "Trace path does not exist: $trace_path" >&2
  exit 2
fi
mkdir -p -- "$2"
output_dir="$(realpath -- "$2")"
scarab_binary="${SCARAB_BINARY:-${repo_dir}/src/build/lab4-submission/scarab}"
if [[ ! -x "$scarab_binary" ]]; then
  echo "Build Scarab first: ./scripts/lab4/build.sh" >&2
  exit 2
fi
scarab_binary="$(realpath -- "$scarab_binary")"
if [[ -e "$output_dir/PARAMS.in" || -e "$output_dir/PARAMS.out" ]]; then
  echo "Choose a fresh output directory to preserve existing results" >&2
  exit 2
fi
cp -- "$repo_dir/configs/lab4/PARAMS.h_conf2" "$output_dir/PARAMS.in"
cd -- "$output_dir"
exec "$scarab_binary" --frontend memtrace --cbp_trace_r0="$trace_path" --output_dir "$output_dir"
