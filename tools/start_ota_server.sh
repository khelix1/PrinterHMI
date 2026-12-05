#!/usr/bin/env bash
set -euo pipefail

script_path="$(realpath -- "${BASH_SOURCE[0]}")"
project_root="$(dirname -- "$(dirname -- "$script_path")")"
build_dir="$project_root/build-idf6-hosted3"
if [[ ! -d "$build_dir" ]]; then
    build_dir="$project_root/build_idf6_hosted3"
fi
if [[ ! -d "$build_dir" ]]; then
    printf 'OTA build directory not found under %s. Build the firmware first with bash tools/build_idf6_hosted3.sh.\n' "$project_root" >&2
    exit 1
fi

cd -- "$build_dir"
printf 'Serving OTA files from %s on port 8000\n' "$PWD"
exec python3 -m http.server 8000 --bind 0.0.0.0
