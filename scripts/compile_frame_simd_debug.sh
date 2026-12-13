#!/usr/bin/env bash
set -euo pipefail

if (( $# < 4 )); then
    echo "usage: $0 WORK_DIR GRAPH_ARCHIVE_DIR AIECOMPILER [ARGS...]" >&2
    exit 2
fi

work_dir="$1"
archive_dir="$2"
shift 2

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
done_file="${archive_dir}/.capture-complete"

rm -rf "${work_dir}" "${archive_dir}"
mkdir -p "${archive_dir}"

"${script_dir}/capture_ggraph.sh" \
    "${work_dir}" "${archive_dir}" "${done_file}" &
watcher_pid=$!
capture_running=1

stop_capture() {
    if (( capture_running )); then
        touch "${done_file}"
        wait "${watcher_pid}" || true
        capture_running=0
    fi
    rm -f "${done_file}"
}

trap stop_capture EXIT INT TERM
"$@"
stop_capture
trap - EXIT INT TERM
