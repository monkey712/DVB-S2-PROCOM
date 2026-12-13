#include <adf.h>
#define __AIE_API_USE_NATIVE_1024B_VECTOR__
#include "aie_api/aie_adf.hpp"

#include "ldpc_oms_layered_simd_f32.hpp"

namespace tc {
namespace aie {
namespace ldpc {
namespace layered {

void ldpc_oms_layered_simd_f32::run(
    adf::input_circular_buffer<
        int16_t,
        adf::extents<adf::inherited_extent>,
        adf::margin<0>>& input,
    adf::output_circular_buffer<int16_t>& output) {

    const int16_t* __restrict channel = input.data();
    int16_t* __restrict posterior = output.data();

#if defined(__AIENGINE__)
    for (unsigned int frame = 0; frame < kFrameBatch; ++frame) {
        const int16_t* __restrict frameIn = &channel[common::frameOffset(frame)];
        int16_t* __restrict frameOut = &posterior[common::frameOffset(frame)];

        initFrameState(frameIn);

        for (unsigned int sweep = 0; sweep < common::kIterations; ++sweep) {
            for (unsigned int b = 0; b < common::kBlockRows; ++b) {
                updateBlockRowSimd(b);
            }
        }

        storeFrameOutput(frameOut);
    }
#else
    for (unsigned int frame = 0; frame < kFrameBatch; ++frame) {
        common::decodeFrameLayeredScalar(
            &channel[common::frameOffset(frame)],
            &posterior[common::frameOffset(frame)]);
    }
#endif
}

} // namespace layered
} // namespace ldpc
} // namespace aie
} // namespace tc
