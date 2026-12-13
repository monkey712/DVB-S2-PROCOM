#!/usr/bin/env python3
"""
Generate sparse Tanner graph parameters for the CCSDS-style H matrices.  
Output is a C++ header with rowPtr/rowVar and
colPtr/colEdge arrays for AIE sparse flooding kernels.
"""
from __future__ import annotations
import argparse
from pathlib import Path


def matrix_dec(dec: int, size: int):
    m = [[0 for _ in range(size)] for _ in range(size)]
    for i in range(size):
        m[i][(i + dec) % size] = 1
    return m


def mat_add(a, b):
    n = len(a)
    return [[(a[i][j] + b[i][j]) & 1 for j in range(n)] for i in range(n)]


def identity(n: int):
    m = [[0 for _ in range(n)] for _ in range(n)]
    for i in range(n):
        m[i][i] = 1
    return m


def zero(n: int):
    return [[0 for _ in range(n)] for _ in range(n)]


def concat_h(blocks):
    rows = len(blocks[0])
    out = []
    for r in range(rows):
        line = []
        for b in blocks:
            line.extend(b[r])
        out.append(line)
    return out


def concat_v(block_rows):
    out = []
    for block in block_rows:
        out.extend(block)
    return out


def build_h(rows: int):
    m = rows // 4
    phi = [matrix_dec(i, m) for i in range(m)]
    idm = identity(m)
    z = zero(m)

    if rows == 64:
        h11 = mat_add(idm, phi[7])
        h22 = mat_add(idm, phi[15])
        h33 = mat_add(idm, phi[15])
        h44 = mat_add(idm, phi[13])
        row0 = concat_h([h11, phi[2], phi[14], phi[6], z, phi[0], phi[13], idm])
        row1 = concat_h([phi[6], h22, phi[0], phi[1], idm, z, phi[0], phi[7]])
        row2 = concat_h([phi[4], phi[1], h33, phi[14], phi[11], idm, z, phi[3]])
        row3 = concat_h([phi[0], phi[1], phi[9], h44, phi[14], phi[1], idm, z])
        return concat_v([row0, row1, row2, row3])

    if rows == 128:
        # CCSDS (N=256, K=128), Z=32.
        # Circulant convention: P_s[i][(i+s) % Z] = 1.
        h11 = mat_add(idm, phi[31])
        h22 = mat_add(idm, phi[30])
        h33 = mat_add(idm, phi[28])
        h44 = mat_add(idm, phi[30])

        row0 = concat_h([h11, phi[15], phi[25], idm, z, phi[20], phi[12], idm])
        row1 = concat_h([phi[28], h22, phi[29], phi[24], idm, z, phi[1], phi[20]])
        row2 = concat_h([phi[8], idm, h33, phi[1], phi[29], idm, z, phi[21]])
        row3 = concat_h([phi[18], phi[30], idm, h44,phi[25], phi[26], idm, z])
        return concat_v([row0, row1, row2, row3])
    
    if rows == 256:
        h11 = mat_add(idm, phi[63])
        h22 = mat_add(idm, phi[61])
        h33 = mat_add(idm, phi[55])
        h44 = mat_add(idm, phi[11])
        row0 = concat_h([h11, phi[30], phi[50], phi[25], z, phi[43], phi[62], idm])
        row1 = concat_h([phi[56], h22, phi[50], phi[23], idm, z, phi[37], phi[26]])
        row2 = concat_h([phi[16], phi[0], h33, phi[27], phi[56], idm, z, phi[43]])
        row3 = concat_h([phi[35], phi[56], phi[62], h44, phi[58], phi[3], idm, z])
        return concat_v([row0, row1, row2, row3])

    raise ValueError("Only rows=64, rows=128, or rows=256 are supported by this generator.")


def sparse_from_h(h):
    m = len(h)
    n = len(h[0])
    row_ptr = [0]
    row_var = []

    for r in range(m):
        for c in range(n):
            if h[r][c]:
                row_var.append(c)
        row_ptr.append(len(row_var))

    e = len(row_var)
    col_edges = [[] for _ in range(n)]
    for edge, v in enumerate(row_var):
        col_edges[v].append(edge)

    col_ptr = [0]
    col_edge = []
    for v in range(n):
        col_edge.extend(col_edges[v])
        col_ptr.append(len(col_edge))

    info_bits_pos = list(range(m))  # G=[I|W] reference uses the first K=M information bits.
    max_check_degree = max(row_ptr[i + 1] - row_ptr[i] for i in range(m))
    return {
        "C": m, "N": n, "K": m, "E": e,
        "MAX_CHECK_DEGREE": max_check_degree,
        "rowPtr": row_ptr, "rowVar": row_var,
        "colPtr": col_ptr, "colEdge": col_edge,
        "infoBitsPos": info_bits_pos,
    }


def arr(name, values, per_line=16):
    body_lines = []
    for i in range(0, len(values), per_line):
        body_lines.append("    " + ", ".join(str(v) for v in values[i:i+per_line]))
    return f"alignas(32) static constexpr uint16_t {name}[{len(values)}] = {{\n" + ",\n".join(body_lines) + "\n};\n"


def emit_code(desc, suffix):
    lines = []
    lines.append(f"namespace ccsds{suffix} {{")
    for key in ["C", "N", "K", "E", "MAX_CHECK_DEGREE"]:
        lines.append(f"static constexpr unsigned int {key} = {desc[key]};")
    lines.append("")
    for name in ["rowPtr", "rowVar", "colPtr", "colEdge", "infoBitsPos"]:
        lines.append(arr(name, desc[name]))
    lines.append(f"}} // namespace ccsds{suffix}\n")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--output",
        default=None,
        help="Output header path. Default: <project>/L1/include/aie/ldpc_ccsds_sparse_params.hpp",
    )
    args = parser.parse_args()

    desc64 = sparse_from_h(build_h(64))
    desc128 = sparse_from_h(build_h(128))
    desc256 = sparse_from_h(build_h(256))
    out = []
    out.append("/* Auto-generated by scripts/gen_ldpc_sparse_params.py. */")
    out.append("#ifndef __LDPC_CCSDS_SPARSE_PARAMS_HPP__")
    out.append("#define __LDPC_CCSDS_SPARSE_PARAMS_HPP__")
    out.append("#include <cstdint>\n")
    out.append("namespace tc { namespace aie { namespace ldpc { namespace params {\n")
    out.append(emit_code(desc64, "64"))
    out.append(emit_code(desc128, "128"))
    out.append(emit_code(desc256, "256"))
    out.append("} } } } // namespace tc::aie::ldpc::params")
    out.append("#endif // __LDPC_CCSDS_SPARSE_PARAMS_HPP__\n")

    project_root = Path(__file__).resolve().parents[1]
    output = Path(args.output) if args.output else project_root / "L1/include/aie/ldpc_ccsds_sparse_params.hpp"
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(out))
    print(f"[gen_ldpc_sparse_params] Wrote {output}")


if __name__ == "__main__":
    main()
