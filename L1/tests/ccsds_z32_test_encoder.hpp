#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <stdexcept>
#include <utility>

#include "ldpc_ccsds_sparse_params_z32.hpp"

namespace ccsds_z32_test {

namespace params = tc::aie::ldpc::params::ccsds128;

using Info = std::array<uint8_t, 128>;
using Codeword = std::array<uint8_t, 256>;

inline bool valid_codeword(const Codeword& word) {
    for (unsigned check = 0; check < 128; ++check) {
        unsigned parity = 0;

        for (unsigned e = params::rowPtr[check];
             e < params::rowPtr[check + 1]; ++e) {
            parity ^= word[params::rowVar[e]];
        }

        if (parity != 0)
            return false;
    }
    return true;
}

inline Codeword encode(const Info& information) {
    // Augmented matrix [Hp | Hu*u] over GF(2).
    std::array<std::bitset<129>, 128> equations{};

    for (unsigned check = 0; check < 128; ++check) {
        unsigned rhs = 0;

        for (unsigned e = params::rowPtr[check];
             e < params::rowPtr[check + 1]; ++e) {
            const unsigned v = params::rowVar[e];

            if (v < 128)
                rhs ^= information[v] & 1U;
            else
                equations[check].flip(v - 128);
        }

        equations[check][128] = rhs;
    }

    // Gauss-Jordan elimination.
    for (unsigned col = 0; col < 128; ++col) {
        unsigned pivot = col;

        while (pivot < 128 && !equations[pivot][col])
            ++pivot;

        if (pivot == 128)
            throw std::runtime_error("Parity matrix is singular");

        std::swap(equations[col], equations[pivot]);

        for (unsigned row = 0; row < 128; ++row) {
            if (row != col && equations[row][col])
                equations[row] ^= equations[col];
        }
    }

    Codeword word{};

    for (unsigned i = 0; i < 128; ++i) {
        word[i] = information[i] & 1U;
        word[128 + i] = equations[i][128] ? 1U : 0U;
    }

    if (!valid_codeword(word))
        throw std::runtime_error("Encoded word fails H*c = 0");

    return word;
}

} // namespace ccsds_z32_test