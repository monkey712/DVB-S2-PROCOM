#!/usr/bin/env bash
set -u

build_root="$1"
archive_root="$2"
done_file="$3"

mkdir -p "${archive_root}"

capture_files() {
    find "${build_root}" -type f \
        \( -name '*_modulo.rpt' -o -name '*_loop.dot' -o \
           -name '*.sfg' -o -name 'sfg.rpt' -o -name 'dot.txt' -o \
           -name 'm*.dot' -o -name '*_bt.rpt' \) \
        -exec cp -f '{}' "${archive_root}/" \; 2>/dev/null || true
}

while [[ ! -f "${done_file}" ]]; do
    capture_files
    sleep 0.02
done

capture_files
