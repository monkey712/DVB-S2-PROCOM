#include "system_settings.h"
#include "ldpc_oms_layered_simd_f32_graph.hpp"

#ifndef LDPC_FRAME_SIMD_F32_INPUT_FILE
#define LDPC_FRAME_SIMD_F32_INPUT_FILE \
    "data/input_node_major_f32.csv"
#endif
#ifndef LDPC_FRAME_SIMD_F32_OUTPUT_FILE
#define LDPC_FRAME_SIMD_F32_OUTPUT_FILE \
    "data/frame_simd_f32_output.csv"
#endif
#ifndef LDPC_FRAME_SIMD_F32_BATCHES
#define LDPC_FRAME_SIMD_F32_BATCHES 4
#endif
using namespace adf;
using namespace tc::aie::ldpc::layered;

class OmsFrameSimdF32TopGraph : public graph {
   public:
    input_plio in;
    output_plio out;
    ldpc_oms_layered_simd_f32_graph<> decoder;

    OmsFrameSimdF32TopGraph() {
        in = input_plio::create("FrameSimdF32In",
                                LDPC_PLIO_WIDTH,
                                LDPC_FRAME_SIMD_F32_INPUT_FILE);
        out = output_plio::create("FrameSimdF32Out",
                                  LDPC_PLIO_WIDTH,
                                  LDPC_FRAME_SIMD_F32_OUTPUT_FILE);
        connect<>(in.out[0], decoder.in);
        connect<>(decoder.out, out.in[0]);
    }
};

OmsFrameSimdF32TopGraph topGraph;

int main() {
    topGraph.init();
    topGraph.run(LDPC_FRAME_SIMD_F32_BATCHES);
    topGraph.end();
    return 0;
}