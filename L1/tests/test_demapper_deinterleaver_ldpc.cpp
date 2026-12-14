#include "ccsds_z32_test_encoder.hpp"
#include "ldpc_oms_layered_common.hpp"
#include "ldpc_oms_layered_z32_wide_reference.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>

namespace scalar = tc::aie::ldpc::layered::common;
namespace wide = ldpc_z32_wide_ref;

// Input is frame-major decimal int16. The first 128 positions are systematic.
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    std::ifstream source(argv[1]);
    if (!source || !scalar::verifyProtographAgainstSparseParams()) return 1;
    std::cout << "frame,info_errors,word_errors,wide_info_errors,syndrome_ok,peak,app_mismatches,decoded_info\n";
    unsigned frame = 0;
    while (std::cin >> std::ws && !std::cin.eof()) {
        ccsds_z32_test::Codeword word{};
        wide::InputFrame input{}, app{};
        for (unsigned i = 0; i < wide::N; ++i) {
            char bit;
            int value;
            if (!(source >> bit) || (bit != '0' && bit != '1') ||
                !(std::cin >> value) || value < -32767 || value > 32767)
                return 2;
            word[i] = bit - '0';
            input[i] = static_cast<int16_t>(value);
        }
        if (!ccsds_z32_test::valid_codeword(word)) return 3;
        scalar::decodeFrameLayeredScalar(input.data(), app.data());
        wide::Stats stats;
        auto reference = wide::decode(input, scalar::kIterations, &stats);
        const auto peak = std::max({stats.max_abs_app, stats.max_abs_q, stats.max_abs_r,
                                    stats.max_abs_updated, stats.max_abs_delta,
                                    stats.max_abs_sub_then_add});
        unsigned errors = 0, info_errors = 0, wide_errors = 0, mismatches = 0;
        for (unsigned i = 0; i < wide::N; ++i) {
            const bool wrong = (app[i] < 0) != bool(word[i]);
            errors += wrong;
            mismatches += app[i] != reference[i];
            if (i < scalar::kK) {
                info_errors += wrong;
                wide_errors += (reference[i] < 0) != bool(word[i]);
            }
        }
        if (peak <= 32767 && mismatches) return 4;
        std::cout << frame++ << ',' << info_errors << ',' << errors << ',' << wide_errors
                  << ',' << scalar::checkSyndromeScalar(app.data()) << ',' << peak
                  << ',' << mismatches << ',';
        for (unsigned i = 0; i < scalar::kK; ++i) std::cout << (app[i] < 0);
        std::cout << '\n';
    }
    source >> std::ws;
    return frame && source.eof() && std::cin.eof() ? 0 : 5;
}
