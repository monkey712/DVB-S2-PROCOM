# LDPC decoder workspace

This workspace contains a CCSDS (256,128), Z=32 layered OMS decoder prototype
for the VEK385 AIE-ML v2 platform. It is the LDPC component workspace for the
planned DVB-S2 ProCom project; the current code is not yet a full DVB-S2 LDPC
decoder or an integrated DVB-S2 receive chain.

## Layout

| Path | Purpose |
| --- | --- |
| `L1/include/aie/`, `L1/src/aie/` | Decoder kernel, helpers, and sparse parameters |
| `L1/tests/` | Host reference and kernel tests |
| `L2/include/aie/` | ADF graph wrapping the kernel |
| `L3/include/aie/`, `L3/src/aie/` | PLIO settings and top-level graph application |
| `scripts/` | Input generation, simulation, profiling, and comparison tools |
| `data/reference/z32_fixed6/` | Fixed host reference data; retained across `make clean` |
| `data/input_node_major_f32.csv` | PLIO input generated from the reference data |
| `results/` | Local run outputs and archived results |

`results/archive/pre_reorganization/` holds simulator output from before this
directory cleanup. Its output has 16,384 samples, while the current input and
default four-batch configuration have 32,768 samples. Treat it as historical
evidence, not validation of the current configuration.

## Host verification

From the project root, with a C++17 compiler and Python 3 available:

```bash
make host-tests
make prepare-data
```

`make host-tests` checks the fixed reference dataset and writes newly generated
reference output under `results/z32_fixed6/`. `make prepare-data` recreates
`data/input_node_major_f32.csv` from the fixed reference input.

## AIE build and simulation

Source the Vitis environment first, then run:

```bash
make compile-f32
make simulate-f32
```

The Makefile targets Vitis 2025.2 and the `vek385_base` platform by default.
`make compile-f32` prepares input data before compiling the L3 top-level graph.
The default simulation runs four batches of 32 frames. `make clean` removes
generated compiler and simulator state while keeping `data/` and `results/`.

The LDPC input/output contract for integration with the other DVB-S2 blocks
still needs to be agreed by the team: frame size and code rate, LLR sign and
quantization, bit order, and stream framing.

## Standalone 16APSK receiver test

The L2 receive graph connects the L1 demapper and deinterleaver kernels.
The L3 test runs one 256-bit codeword per graph iteration. This fixture uses
MODCOD 18 constellation geometry with the first 128 CCSDS test words in
`data/reference/z32_fixed6/transmitted_bits.txt`. It exercises the team's
short-code prototype. It does not implement full DVB-S2 FEC framing.

Run from the repository root. The two simulator targets require Vitis 2025.2
and use the same `PLATFORM_XPFM` as the LDPC build.

```bash
make test-demapper
make x86sim-demapper
make simulate-demapper                         # quick hardware simulation, 4 frames
make simulate-demapper RX_HW_FRAMES=128        # optional full hardware simulation
```

The host test checks the clean IQ fixture against the reference bits and
computes max-log LLRs from squared Euclidean distances. Host and x86 tests use
128 frames (32,768 LLRs). Hardware simulation uses the first 4 frames
(1,024 LLRs) by default. Set `RX_HW_FRAMES` from 1 to 128 to select a
different prefix. Each simulator test compares every requested LLR to
the reference before running the scalar and wide LDPC decoders. Outputs stay under `build/demapper/`, with separate
`x86sim/` and `hw/` directories. The existing LDPC input file is unchanged.

Test interface (pending team agreement):

- Input is 64 signed Q12 I/Q pairs per frame. For symbol s the four label
  bits, MSB first, are codeword positions s, s+64, s+128 and s+192.
- Output is frame-major signed int16. Positive favors 0, negative favors 1.
  For this fixture divide the minimum squared distance for bit 1 minus
  that for bit 0 (in integer IQ units) by 2^19. Round to nearest with
  ties away from zero and clip to [-12, 12].
- The graph writes raw PLIO text. The checker converts it to `ldpc_input.csv`
  with the team's `plio_io.py`. Each row holds LLRs 2j and 2j+1 in order,
  TKEEP=-1 and TLAST=1 only on the last row of the selected file.
  The 4-frame output is for quick checks. Use 128 frames for the default
  four-batch LDPC input.

## Team Git workflow

Use one shared repository for the project. Each contributor clones it and works
on a short-lived branch for one change, such as `feature/ldpc-kernel`,
`feature/bch-decoder`, or `feature/demapper`. Open a pull request into `main`
after running the relevant tests. Keep generated Vitis build files and local
run outputs out of commits; add only reviewed evidence under `results/archive/`.

The two BCH contributors should use separate branches for separate changes in
the same BCH component. Before connecting components, agree on the interface
contract above and review changes to shared graph and build files together.
