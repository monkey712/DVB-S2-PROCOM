#!/usr/bin/env bash
set -euo pipefail

if (( $# != 7 && $# != 8 )); then
    echo "usage: $0 VARIANT WORK_DIR RESULT_ROOT WIDTH BATCHES LANES WORDS_PER_BATCH [REFERENCE]" >&2
    exit 2
fi

variant="$1"
work_dir="$2"
result_root="$3"
width="$4"
batches="$5"
lanes="$6"
words_per_batch="$7"
reference="${8:-}"
if [[ -z "${reference}" ]]; then
    result_dir="${result_root}/${variant}/basic"
else
    result_dir="${result_root}/${variant}/correctness"
fi
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

mkdir -p "${result_dir}"
aiesimulator --pkg-dir="${work_dir}" --hang-detect-time=1000000 \
    --output-dir="${result_dir}/aiesimulator_output" \
    2>&1 | tee "${result_dir}/aiesimulator.log"

cp "${result_dir}/aiesimulator_output/data/frame_simd_${width}_output.csv" \
    "${result_dir}/output.csv"
if [[ -z "${reference}" ]]; then
    PYTHONPATH="${script_dir}" python3 - "${result_dir}/output.csv" \
        "$((words_per_batch * batches))" <<'PY'
import sys
from plio_io import read_ints

actual = len(read_ints(sys.argv[1]))
expected = int(sys.argv[2])
if actual != expected:
    raise SystemExit(f"[frame-simd-basic] FAIL samples={actual} expected={expected}")
print(f"[frame-simd-basic] PASS samples={actual} expected={expected}")
PY
    exit 0
fi
PYTHONPATH="${script_dir}" python3 "${script_dir}/slice_frame_simd_batches.py" \
    --input "${reference}" \
    --output "${result_dir}/scalar_reference.csv" \
    --first-batch 0 --batches "${batches}" --words-per-batch "${words_per_batch}"
PYTHONPATH="${script_dir}" python3 \
    "${script_dir}/compare_frame_simd_f16_f32_output.py" \
    --sim "${result_dir}/output.csv" \
    --ref "${result_dir}/scalar_reference.csv" \
    --frames "$((lanes * batches))" --batch "${lanes}" \
    --report "${result_dir}/aie_exactness.txt"
