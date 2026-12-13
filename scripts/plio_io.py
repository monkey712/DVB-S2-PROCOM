"""Helpers for AMD AI Engine PLIO CSV files and legacy text vectors."""

import csv
import os
import re


_NUMBER_RE = re.compile(r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?")


def _format_value(value, value_format):
    if value_format == "float":
        return f"{float(value):.9g}"
    return str(int(value))


def write_values(path, values, values_per_line=1, value_format="int"):
    """Write legacy whitespace-separated simulator vectors."""
    if values_per_line <= 0:
        raise ValueError("values_per_line must be positive")

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w") as f:
        for idx in range(0, len(values), values_per_line):
            line = values[idx:idx + values_per_line]
            f.write(" ".join(_format_value(value, value_format) for value in line))
            f.write("\n")


def write_plio_csv(path, values, values_per_line=1, value_format="int"):
    """Write AMD AI Engine PLIO CSV input.

    values_per_line is the number of D columns. For a 32-bit PLIO this is
    typically 2 for int16 ONMS input and 1 for float/int32 BP input.
    """
    if values_per_line <= 0:
        raise ValueError("values_per_line must be positive")
    if len(values) % values_per_line != 0:
        raise ValueError(
            f"CSV PLIO values are not aligned: count={len(values)}, "
            f"D columns={values_per_line}"
        )

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    header = ["CMD"] + ["D"] * values_per_line + ["TLAST", "TKEEP"]
    rows = len(values) // values_per_line
    with open(path, "w", newline="") as f:
        writer = csv.writer(f, lineterminator="\n")
        writer.writerow(header)
        for row_idx in range(rows):
            begin = row_idx * values_per_line
            line = values[begin:begin + values_per_line]
            tlast = 1 if row_idx == rows - 1 else 0
            writer.writerow(
                ["DATA"]
                + [_format_value(value, value_format) for value in line]
                + [str(tlast), "-1"]
            )


def _first_nonempty_line(path):
    with open(path, newline="") as f:
        for line in f:
            if line.strip():
                return line
    return ""


def _read_csv_values(path):
    values = []
    with open(path, newline="") as f:
        reader = csv.reader(f)
        header = next(reader, None)
        if not header:
            return values

        normalized = [column.strip().upper() for column in header]
        data_columns = [idx for idx, column in enumerate(normalized) if column == "D"]
        if not data_columns:
            raise ValueError(f"CSV file has no D columns: {path}")

        for row in reader:
            if not row:
                continue
            cmd = row[0].strip().upper()
            if not cmd or cmd.startswith("COMMENT") or cmd.startswith("STALL"):
                continue
            if not cmd.startswith("DATA"):
                continue

            repeat = 1
            if ":" in cmd:
                _, repeat_text = cmd.split(":", 1)
                repeat = int(repeat_text)

            row_values = []
            for idx in data_columns:
                if idx >= len(row):
                    continue
                text = row[idx].strip()
                if text:
                    row_values.append(text)
            for _ in range(repeat):
                values.extend(row_values)
    return values


def _read_text_values(path):
    values = []
    with open(path) as f:
        for line in f:
            text = line.strip()
            if not text or text.startswith("#") or text.startswith("T ") or text == "TLAST":
                continue
            values.extend(_NUMBER_RE.findall(text))
    return values


def read_values(path):
    """Read numeric payload values from AMD PLIO CSV or legacy text output."""
    first = _first_nonempty_line(path)
    if first.strip().upper().startswith("CMD"):
        return _read_csv_values(path)
    return _read_text_values(path)


def read_ints(path):
    return [int(float(value)) for value in read_values(path)]


def read_floats(path):
    return [float(value) for value in read_values(path)]
