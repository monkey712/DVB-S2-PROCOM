#!/usr/bin/env python3
"""Compare a frame-SIMD simulator PLIO output with its metadata-free scalar output."""

import argparse
import pathlib

from plio_io import read_ints


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sim", type=pathlib.Path, required=True)
    parser.add_argument("--ref", type=pathlib.Path, required=True)
    parser.add_argument("--frames", type=int, required=True)
    parser.add_argument("--batch", type=int, choices=(16, 32), required=True)
    parser.add_argument("--report", type=pathlib.Path, required=True)
    args = parser.parse_args()
    sim = read_ints(args.sim)
    ref = read_ints(args.ref)
    expected = args.frames * 128
    if len(sim) != expected or len(ref) != expected:
        raise SystemExit(
            f"expected {expected} values: sim={len(sim)} ref={len(ref)}"
        )
    app = sum(a != b for a, b in zip(sim, ref))
    hard = sum((a < 0) != (b < 0) for a, b in zip(sim, ref))
    maximum = max((abs(a - b) for a, b in zip(sim, ref)), default=0)
    status = "PASS" if app == 0 and hard == 0 else "FAIL"
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(
        "\n".join(
            [
                f"status={status}",
                f"frames={args.frames}",
                f"frame_batch={args.batch}",
                f"app_mismatch={app}",
                f"hard_bit_mismatch={hard}",
                f"max_app_error={maximum}",
                "",
            ]
        ),
        encoding="utf-8",
    )
    print(
        f"[frame-simd-aie-exactness] {status} frames={args.frames} "
        f"app={app} hard={hard} max={maximum}"
    )
    return 0 if status == "PASS" else 1


if __name__ == "__main__":
    raise SystemExit(main())
