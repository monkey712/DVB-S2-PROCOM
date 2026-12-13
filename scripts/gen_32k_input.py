#!/usr/bin/env python3
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

from plio_io import read_ints, write_plio_csv

def main():
    """Generate a 32768 element input vector for the AMD AI Engine PLIO testbench."""
    source_file = pathlib.Path("data/reference/z32_fixed6/input_frame_major.txt")
    values = read_ints(source_file)[:32768]
    assert len(values) == 32768, f"Expected 32768 samples, got {len(values)}"
    output_csv = pathlib.Path("data/input_node_major_f32.csv")
    write_plio_csv(output_csv, values, values_per_line=2)
    print(f"Created {output_csv} with {len(values)} samples.")

if __name__ == "__main__":
    main()


