#include "demapper_deinterleaver_simd_graph.hpp"

ReceiveGraph receiver;

#if defined(__AIESIM__) || defined(__X86SIM__)
#ifndef RX_SIM_FRAMES
#define RX_SIM_FRAMES rx::frames
#endif
static_assert(RX_SIM_FRAMES > 0 && RX_SIM_FRAMES <= rx::frames, "Invalid frame count");

int main()
{
    receiver.init();
    receiver.run(RX_SIM_FRAMES);
    receiver.end();
    return 0;
}
#endif
