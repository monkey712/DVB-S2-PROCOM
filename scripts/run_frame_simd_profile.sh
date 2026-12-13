#!/usr/bin/env bash
set -euo pipefail

if (( $# != 3 )); then
    echo "usage: $0 VARIANT WORK_DIR RESULT_ROOT" >&2
    exit 2
fi

variant="$1"
work_dir="$2"
result_root="$3"
profile_dir="${result_root}/${variant}/profile"

mkdir -p "${profile_dir}"
rm -rf aiesimulator_output
aiesimulator --pkg-dir="${work_dir}" --profile --hang-detect-time=1000000 \
    2>&1 | tee "${profile_dir}/aiesimulator.log"

cp aiesimulator_output/profile_instr_*.txt "${profile_dir}/"
cp aiesimulator_output/profile_funct_*.txt "${profile_dir}/"
