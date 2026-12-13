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

## Team Git workflow

Use one shared repository for the project. Each contributor clones it and works
on a short-lived branch for one change, such as `feature/ldpc-kernel`,
`feature/bch-decoder`, or `feature/demapper`. Open a pull request into `main`
after running the relevant tests. Keep generated Vitis build files and local
run outputs out of commits; add only reviewed evidence under `results/archive/`.

The two BCH contributors should use separate branches for separate changes in
the same BCH component. Before connecting components, agree on the interface
contract above and review changes to shared graph and build files together.
