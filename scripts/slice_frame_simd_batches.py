#!/usr/bin/env python3
"""Slice complete F16 node-major batches from a PLIO CSV dataset."""

import argparse

from plio_io import read_ints, write_plio_csv


DEFAULT_WORDS_PER_BATCH = 128 * 16


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--first-batch", type=int, required=True)
    parser.add_argument("--batches", type=int, required=True)
    parser.add_argument(
        "--words-per-batch", type=int, default=DEFAULT_WORDS_PER_BATCH
    )
    args = parser.parse_args()
    if args.first_batch < 0 or args.batches <= 0:
        raise SystemExit("first batch must be nonnegative and batches positive")
    values = read_ints(args.input)
    if args.words_per_batch <= 0:
        raise SystemExit("words per batch must be positive")
    first = args.first_batch * args.words_per_batch
    end = first + args.batches * args.words_per_batch
    if end > len(values):
        raise SystemExit(
            f"Slice [{first},{end}) exceeds {len(values)} input words"
        )
    write_plio_csv(args.output, values[first:end], values_per_line=2)
    print(
        f"[slice-frame-simd] PASS first_batch={args.first_batch} "
        f"batches={args.batches} words={end - first}"
    )


if __name__ == "__main__":
    main()
