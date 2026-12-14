#include "demapper_deinterleaver_simd.hpp"
#include "demapper_deinterleaver_params.hpp"

#include <aie_api/aie.hpp>
#include <climits>

namespace {
constexpr int lanes = 16;

int16 quantize_distance_delta(int delta)
{
    const int magnitude = delta < 0 ? -delta : delta;
    const int rounded = (magnitude + (1 << (rx::distance_shift - 1))) >> rx::distance_shift;
    const int clipped = rounded < rx::llr_limit ? rounded : rx::llr_limit;
    return static_cast<int16>(delta < 0 ? -clipped : clipped);
}
}

void demap(adf::input_buffer<int16>& input, adf::output_buffer<int16>& output)
{
    const int16* samples = input.data();
    int16* llrs = output.data();
    for (int symbol = 0; symbol < rx::symbols; ++symbol) {
        int metric[rx::points];
        for (int base = 0; base < rx::points; base += lanes) {
            auto i = aie::load_v<lanes>(rx::i_coord + base);
            auto q = aie::load_v<lanes>(rx::q_coord + base);
            auto dot = aie::mul<acc48>(i, samples[2 * symbol]);
            dot = aie::mac(dot, q, samples[2 * symbol + 1]);
            alignas(32) int products[lanes];
            aie::store_v(products, dot.to_vector<int>(0));

            // The received sample's squared norm cancels when taking the LLR difference.
            for (int n = 0; n < lanes && base + n < rx::points; ++n)
                metric[base + n] = rx::energy[base + n] - 2 * products[n];
        }
        for (int bit = 0; bit < rx::bits_per_symbol; ++bit) {
            const int mask = 1 << (rx::bits_per_symbol - 1 - bit);
            int minimum[2] = {INT_MAX, INT_MAX};
            for (int label = 0; label < rx::points; ++label) {
                const int group = (label & mask) != 0;
                if (metric[label] < minimum[group])
                    minimum[group] = metric[label];
            }
            llrs[symbol * rx::bits_per_symbol + bit] =
                quantize_distance_delta(minimum[1] - minimum[0]);
        }
    }
    for (int index = rx::symbols * rx::bits_per_symbol; index < rx::mapper_words; ++index)
        llrs[index] = 0;
}

void deinterleave(adf::input_buffer<int16>& input, adf::output_buffer<int16>& output)
{
    const int16* mapper_order = input.data();
    int16* codeword_order = output.data();
    for (int bit = 0; bit < rx::frame_bits; ++bit)
        codeword_order[bit] = mapper_order[rx::mapper_index[bit]];
}
