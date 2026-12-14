"""Verify the 16APSK test fixture and optionally compare simulated LLRs."""
import argparse
import csv
from math import cos, radians, sqrt
from pathlib import Path
import subprocess

from plio_io import read_values, write_plio_csv

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = ROOT / "data/reference"
FIXTURE_FRAMES = 128
N = 256


def constellation():
    # Unit mean energy, 16APSK ring ratio 3.15, Q12 coordinates.
    inner = 2 * 4096 / sqrt(1 + 3 * 3.15**2)
    for radius, angle in ((3.15, 45), (3.15, 15), (3.15, 75), (1, 45)):
        i = round(inner * radius * cos(radians(angle)))
        q = round(inner * radius * cos(radians(90 - angle)))
        yield from ((i, q), (i, -q), (-i, q), (-i, -q))


def reference_llrs(words):
    points = list(constellation())
    samples = (REFERENCE / "demapper_modcod18/iq.txt").read_text().splitlines()
    if len(samples) != FIXTURE_FRAMES * 64:
        raise ValueError("Expected 64 IQ pairs per frame")
    output = [0] * len(words)
    for index, line in enumerate(samples[:len(words) // 4]):
        i, q = map(int, line.split())
        frame, symbol = divmod(index, 64)
        positions = [frame * N + symbol + 64 * b for b in range(4)]
        label = sum(words[pos] << (3 - b) for b, pos in enumerate(positions))
        if (i, q) != points[label]:
            raise ValueError(f"IQ mismatch at frame {frame}, symbol {symbol}")
        distances = [(i - x)**2 + (q - y)**2 for x, y in points]
        for b, pos in enumerate(positions):
            mask = 8 >> b
            d0 = min(d for k, d in enumerate(distances) if not k & mask)
            d1 = min(d for k, d in enumerate(distances) if k & mask)
            magnitude = min(12, (abs(d1 - d0) + 2**18) // 2**19)
            output[pos] = magnitude if d1 >= d0 else -magnitude
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoder", type=Path)
    parser.add_argument("simulation", type=Path, nargs="?")
    parser.add_argument("--frames", type=int, default=FIXTURE_FRAMES)
    args = parser.parse_args()
    if not 1 <= args.frames <= FIXTURE_FRAMES:
        parser.error(f"--frames must be between 1 and {FIXTURE_FRAMES}")
    words = list(map(int, (REFERENCE / "z32_fixed6/transmitted_bits.txt")
                     .read_text().split()[:args.frames * N]))
    if len(words) != args.frames * N or set(words) - {0, 1}:
        raise ValueError("Invalid LDPC reference words")
    expected = reference_llrs(words)
    values = expected
    if args.simulation:
        values = list(map(int, read_values(args.simulation)))
        if len(values) != len(expected):
            raise ValueError(f"Expected {len(expected)} LLRs, got {len(values)}")
        for index, (actual, ref) in enumerate(zip(values, expected)):
            if actual != ref:
                raise ValueError(f"LLR {index}: expected {ref}, got {actual}")
    if [int(v < 0) for v in values] != words:
        raise ValueError("Hard decisions do not reproduce the source codewords")
    source = Path("codewords.txt")
    source.write_text("".join(map(str, words)))
    result = subprocess.run([args.decoder.resolve(), source], check=True, text=True,
                            input=" ".join(map(str, values)), stdout=subprocess.PIPE)
    rows = list(csv.DictReader(result.stdout.splitlines()))
    if len(rows) != args.frames:
        raise ValueError("Incomplete LDPC results")
    for row in rows:
        if (row["syndrome_ok"] != "1" or int(row["peak"]) > 32767 or
                any(int(row[key]) for key in ("info_errors", "word_errors",
                                             "wide_info_errors", "app_mismatches"))):
            raise ValueError(f"LDPC failure in frame {row['frame']}")
    Path("decoder.csv").write_text(result.stdout)
    write_plio_csv("ldpc_input.csv", values, values_per_line=2)
    print(f"PASS: {args.simulation or 'host reference'}, {len(values)} LLRs, "
          f"{args.frames} error-free LDPC frames")


if __name__ == "__main__":
    main()
