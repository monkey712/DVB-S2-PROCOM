#pragma once

#include "demapper_deinterleaver_simd.hpp"
#include "demapper_deinterleaver_params.hpp"

class ReceiveGraph : public adf::graph {
public:
    adf::input_plio iq = adf::input_plio::create("iq_in", adf::plio_32_bits, "iq.txt");
    adf::output_plio llr = adf::output_plio::create("llr_out", adf::plio_32_bits, "llr.txt");
    adf::kernel demapper = adf::kernel::create(demap);
    adf::kernel deinterleaver = adf::kernel::create(deinterleave);

    ReceiveGraph()
    {
        adf::source(demapper) = "demapper_deinterleaver_simd.cpp";
        adf::source(deinterleaver) = "demapper_deinterleaver_simd.cpp";
        adf::runtime<adf::ratio>(demapper) = 0.8;
        adf::runtime<adf::ratio>(deinterleaver) = 0.7;
        adf::connect<>(iq.out[0], demapper.in[0]);
        adf::connect<>(demapper.out[0], deinterleaver.in[0]);
        adf::connect<>(deinterleaver.out[0], llr.in[0]);
        adf::dimensions(demapper.in[0]) = {rx::iq_words};
        adf::dimensions(demapper.out[0]) = {rx::mapper_words};
        adf::dimensions(deinterleaver.in[0]) = {rx::mapper_words};
        adf::dimensions(deinterleaver.out[0]) = {rx::frame_bits};
    }
};
