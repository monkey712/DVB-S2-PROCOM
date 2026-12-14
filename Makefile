SHELL := /bin/bash
.DEFAULT_GOAL := help
.SECONDARY:

PROJ_DIR := $(abspath .)
AIE_SRC_DIR := $(PROJ_DIR)/L3/src/aie
L3_INCLUDE_DIR := $(PROJ_DIR)/L3/include/aie
DATA_DIR := $(PROJ_DIR)/data
SCRIPT_DIR := $(PROJ_DIR)/scripts
L1_TEST_DIR := $(PROJ_DIR)/L1/tests
RESULT_DIR ?= $(PROJ_DIR)/results
DEBUG_DIR ?= $(PROJ_DIR)/debug
BUILD_DIR ?= $(PROJ_DIR)/build

CLEAN_GENERATED_DIRS := \
	$(PROJ_DIR)/build \
	$(PROJ_DIR)/debug \
	$(PROJ_DIR)/aiesimulator_output \
	$(PROJ_DIR)/x86simulator_output \
	$(PROJ_DIR)/.Xil \
	$(PROJ_DIR)/Work \
	$(SCRIPT_DIR)/__pycache__

CLEAN_GENERATED_FILES := \
	$(PROJ_DIR)/.AIE_SIM_CMD_LINE_OPTIONS \
	$(PROJ_DIR)/AIECompiler.log \
	$(PROJ_DIR)/AIESimulator.log \
	$(PROJ_DIR)/aiesimulator_debug.log \
	$(PROJ_DIR)/Map_Report.csv \
	$(PROJ_DIR)/libadf.a \
	$(PROJ_DIR)/sol.db \
	$(PROJ_DIR)/xcd.log \
	$(PROJ_DIR)/ISS_RPC_SERVER_PORT \
	$(PROJ_DIR)/pl_sample_counts \
	$(PROJ_DIR)/throughput_info.json \
	$(PROJ_DIR)/diag_report.log \
	$(PROJ_DIR)/qemu_rp.log \
	$(PROJ_DIR)/xsc_report.log

LAYERED_F32_GRAPH := $(AIE_SRC_DIR)/test_oms_layered_simd_f32.cpp

# One Z=32 F32 batch contains 32 frames (32 * 256 = 8192 int16 LLRs = 16384 bytes).
F32_BATCHES ?= 4

PLATFORM_REPO_PATHS ?= $(XILINX_VITIS)/base_platforms
PFM_NAME ?= vek385_base
PLATFORM_XPFM ?= $(PLATFORM_REPO_PATHS)/$(PFM_NAME)/$(PFM_NAME).xpfm

AIE_FLAGS = -v
AIE_FLAGS += --include=$(XILINX_VITIS)/aietools/include
AIE_FLAGS += --include=$(AIE_SRC_DIR)
AIE_FLAGS += --include=$(L3_INCLUDE_DIR)
AIE_FLAGS += --include=$(DATA_DIR)
AIE_FLAGS += --include=$(PROJ_DIR)/L1/include/aie
AIE_FLAGS += --include=$(PROJ_DIR)/L1/src/aie
AIE_FLAGS += --include=$(PROJ_DIR)/L2/include/aie
AIE_FLAGS += --platform=$(PLATFORM_XPFM)

GGRAPH_FLAGS := --keep-intermediate-results=1
GGRAPH_FLAGS += --Xchess=main:backend.mist2.xargs=-ggraph

.PHONY: FORCE help clean prepare-data check-aie-env check-f32-batches \
        host-tests compile-f32 simulate-f32 profile-f32 debug-f32

FORCE:

help:
	@printf '%s\n' \
	  'CCSDS (256,128), Z=32 Intra-Frame Protograph-Layered OMS Decoder (F32 / AIE-ML v2)' \
	  '' \
	  'Offline Host Verification (No Vitis license required):' \
	  '  make host-tests' \
	  '  make test-demapper       Verify the 16APSK fixture and host LDPC decoding' \
	  '  make prepare-data        Recreate the PLIO input from data/reference' \
	  '' \
	  'AIE-ML v2 Hardware Compile & Simulation (Requires Vitis on school server):' \
	  '  make compile-f32          Compile ADF graph for VEK385 (vek385_base)' \
	  '  make simulate-f32         Run cycle-accurate aiesimulator' \
	  '  make x86sim-demapper     Verify receiver graph in x86simulator' \
	  '  make simulate-demapper   Verify receiver graph in aiesimulator' \
	  '  make profile-f32          Collect instruction/function profile' \
	  '  make debug-f32            Extract assembly (.lst), map, and dependency graph' \
	  '  make clean                Remove generated build/sim artifacts; keep results' \
	  '' \
	  'Default: F32_BATCHES=4 (128 frames, 32 frames/batch). For a quick run: make simulate-f32 F32_BATCHES=1'

clean:
	rm -rf -- $(CLEAN_GENERATED_DIRS)
	rm -f -- $(CLEAN_GENERATED_FILES)

prepare-data:
	python3 $(SCRIPT_DIR)/gen_32k_input.py

check-aie-env:
	@test -n "$(XILINX_VITIS)" || { \
	  echo 'Source Vitis first: source <VITIS_ROOT>/settings64.sh'; \
	  exit 1; \
	}
	@test -f "$(PLATFORM_XPFM)" || { \
	  echo "Platform not found: $(PLATFORM_XPFM)"; \
	  exit 1; \
	}

check-f32-batches:
	@test "$(F32_BATCHES)" -ge 1 -a "$(F32_BATCHES)" -le 4 || { \
	  echo 'F32_BATCHES must be in [1, 4] (32 frames/batch, 8192 LLRs/batch).'; \
	  exit 1; \
	}

# Runs on any Linux machine with g++ (no Vitis license required)
host-tests: FORCE
	mkdir -p $(BUILD_DIR)/host
	$(CXX) -std=c++17 -O2 -Wall -Wextra \
	  -I$(PROJ_DIR)/L1/include/aie -I$(L1_TEST_DIR) \
	  $(L1_TEST_DIR)/test_ldpc_oms_layered_f32.cpp -o $(BUILD_DIR)/host/test_layered_f32
	$(BUILD_DIR)/host/test_layered_f32
	$(CXX) -std=c++17 -O2 -Wall -Wextra \
	  -I$(PROJ_DIR)/L1/include/aie -I$(L1_TEST_DIR) \
	  $(L1_TEST_DIR)/test_ldpc_oms_layered_z32_wide_reference.cpp -o $(BUILD_DIR)/host/test_z32_wide_ref
	$(BUILD_DIR)/host/test_z32_wide_ref $(RESULT_DIR)/z32_fixed6

compile-f32: FORCE check-aie-env check-f32-batches prepare-data
	mkdir -p $(BUILD_DIR)
	aiecompiler --target=hw $(AIE_FLAGS) \
	  --Xpreproc=-DLDPC_FRAME_SIMD_F32_BATCHES=$(F32_BATCHES) \
	  --workdir=$(BUILD_DIR)/layered_f32_oms $(LAYERED_F32_GRAPH)

simulate-f32: compile-f32
	$(SCRIPT_DIR)/run_frame_simd_simulation.sh \
	  layered_f32_oms $(BUILD_DIR)/layered_f32_oms $(RESULT_DIR) f32 $(F32_BATCHES) 32 8192

profile-f32: compile-f32
	$(SCRIPT_DIR)/run_frame_simd_profile.sh \
	  layered_f32_oms $(BUILD_DIR)/layered_f32_oms $(RESULT_DIR)

debug-f32: FORCE check-aie-env check-f32-batches prepare-data
	$(SCRIPT_DIR)/compile_frame_simd_debug.sh \
	  $(BUILD_DIR)/layered_f32_oms_debug $(DEBUG_DIR)/layered_f32_oms/dependency_graph/raw \
	  aiecompiler --target=hw $(AIE_FLAGS) $(GGRAPH_FLAGS) \
	  --Xpreproc=-DLDPC_FRAME_SIMD_F32_BATCHES=$(F32_BATCHES) \
	  --workdir=$(BUILD_DIR)/layered_f32_oms_debug $(LAYERED_F32_GRAPH)

# Standalone receiver test. Keep PLIO and simulator state separate from LDPC.
RX_DIR := $(BUILD_DIR)/demapper
RX_GRAPH := $(AIE_SRC_DIR)/test_demapper_deinterleaver_simd.cpp
RX_CHECK := $(SCRIPT_DIR)/check_demapper.py

.PHONY: test-demapper x86sim-demapper simulate-demapper
test-demapper:
	mkdir -p $(RX_DIR)
	$(CXX) -std=c++17 -O2 -Wall -Wextra -I$(PROJ_DIR)/L1/include/aie \
	  $(L1_TEST_DIR)/test_demapper_deinterleaver_ldpc.cpp -o $(RX_DIR)/decoder
	cd $(RX_DIR) && python3 $(RX_CHECK) ./decoder

# Some Linux distributions keep asm/ only under the multiarch include path.
# Expose only asm/ to the bundled compiler to avoid mixing libc headers.
ifeq ($(wildcard /usr/include/asm),)
ifneq ($(wildcard /usr/include/x86_64-linux-gnu/asm/errno.h),)
x86sim-demapper simulate-demapper: export CPLUS_INCLUDE_PATH := $(RX_DIR)/headers$(if $(CPLUS_INCLUDE_PATH),:$(CPLUS_INCLUDE_PATH))
x86sim-demapper simulate-demapper: $(RX_DIR)/headers/asm
$(RX_DIR)/headers/asm:
	mkdir -p $(@D)
	ln -s /usr/include/x86_64-linux-gnu/asm $@
endif
endif

RX_HW_FRAMES ?= 4
x86sim-demapper: RX_COUNT := 128
simulate-demapper: RX_COUNT := $(RX_HW_FRAMES)
x86sim-demapper: RX_TARGET := x86sim
x86sim-demapper: RX_SIM := x86simulator
simulate-demapper: RX_TARGET := hw
simulate-demapper: RX_SIM := aiesimulator
x86sim-demapper simulate-demapper: check-aie-env test-demapper
	@[[ "$(RX_COUNT)" =~ ^[1-9][0-9]{0,2}$$ && "$(RX_COUNT)" -le 128 ]] || { echo "RX_HW_FRAMES must be in [1,128]"; exit 1; }
	mkdir -p $(RX_DIR)/$(RX_TARGET)
	cd $(RX_DIR)/$(RX_TARGET) && \
	  head -n $$((64 * $(RX_COUNT))) $(DATA_DIR)/reference/demapper_modcod18/iq.txt > iq.txt && \
	  aiecompiler --target=$(RX_TARGET) $(AIE_FLAGS) --Xpreproc=-DRX_SIM_FRAMES=$(RX_COUNT) $(RX_GRAPH) && \
	  $(RX_SIM) --pkg-dir=Work && \
	  python3 $(RX_CHECK) ../decoder $(RX_SIM)_output/llr.txt --frames $(RX_COUNT)
