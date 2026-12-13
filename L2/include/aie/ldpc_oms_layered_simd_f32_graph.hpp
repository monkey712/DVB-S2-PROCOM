#ifndef __LDPC_OMS_LAYERED_SIMD_F32_GRAPH_HPP__
#define __LDPC_OMS_LAYERED_SIMD_F32_GRAPH_HPP__

#include <adf.h>

#include "ldpc_oms_layered_simd_f32.hpp"

namespace tc {
namespace aie {
namespace ldpc {
namespace layered {

template <unsigned int DecoderColumn = 24,
          unsigned int DecoderRow = 2>
class ldpc_oms_layered_simd_f32_graph : public adf::graph {
   public:
    using kernel_type = ldpc_oms_layered_simd_f32;

    adf::port<input> in;
    adf::port<output> out;
    adf::kernel decoder;

    ldpc_oms_layered_simd_f32_graph() {
        static_assert(DecoderColumn > 0 && DecoderColumn < 36,
                      "Layered F32 decoder requires a west memory tile.");
        static_assert(DecoderRow > 0 && DecoderRow < 4 &&
                          (DecoderRow & 1U) == 0U,
                      "Layered F32 placement requires an even interior row.");

        decoder = adf::kernel::create_object<kernel_type>();
        adf::connect<>(in, decoder.in[0]);
        adf::dimensions(decoder.in[0]) = {kernel_type::kInputVSize};
        adf::connect<>(decoder.out[0], out);
        adf::dimensions(decoder.out[0]) = {kernel_type::kOutputVSize};

        adf::source(decoder) = "L1/src/aie/ldpc_oms_layered_simd_f32.cpp";
        adf::headers(decoder) = {
            "L1/include/aie/ldpc_oms_layered_simd_f32.hpp",
            "L1/include/aie/ldpc_oms_layered_common.hpp",
            "L1/include/aie/ldpc_onms_frame_simd_common.hpp",
            "L1/include/aie/ldpc_device_defs.h",
            "L1/include/aie/ldpc_ccsds_sparse_params_z32.hpp",
            "L1/include/aie/ldpc_ccsds_sparse_params.hpp"
        };

        adf::runtime<adf::ratio>(decoder) = 0.85;
        adf::stack_size(decoder) = 2048;
        adf::location<adf::kernel>(decoder) =
            adf::tile(DecoderColumn, DecoderRow);

        adf::location<adf::stack>(decoder) =
            adf::address(DecoderColumn, DecoderRow, 0);

           adf::location<adf::buffer>(decoder.in[0]) = {
            adf::address(DecoderColumn - 1, DecoderRow, 0),       // Bank 0, 1
            adf::address(DecoderColumn - 1, DecoderRow, 16384)    // Bank 2, 3
        };
        adf::location<adf::buffer>(decoder.out[0]) = {
            adf::address(DecoderColumn - 1, DecoderRow, 32768),   // Bank 4, 5
            adf::address(DecoderColumn - 1, DecoderRow, 49152)    // Bank 6, 7
        };
    }
};

} // namespace layered
} // namespace ldpc
} // namespace aie
} // namespace tc

#endif // __LDPC_OMS_LAYERED_SIMD_F32_GRAPH_HPP__
