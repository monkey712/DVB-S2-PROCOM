#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "ldpc_ccsds_sparse_params_z32.hpp"

namespace ldpc_z32_wide_ref {

namespace params = tc::aie::ldpc::params::ccsds128;

constexpr unsigned N = 256;
constexpr unsigned C = 128;
constexpr unsigned E = 1024;
constexpr unsigned Z = 32;
constexpr unsigned Layers = 4;
constexpr unsigned Degree = 8;

constexpr int64_t Beta = 4;


static_assert(params::N == N && params::K == 128);
static_assert(params::C == C && params::E == E);
static_assert(params::MAX_CHECK_DEGREE == Degree);

using InputFrame = std::array<int16_t, N>;
using AppFrame   = std::array<int64_t, N>;

struct Stats {
    int64_t max_abs_q = 0;
    int64_t max_abs_r = 0;
    int64_t max_abs_app = 0;
    int64_t max_abs_updated = 0;
    int64_t max_abs_delta = 0;
    int64_t max_abs_sub_then_add = 0;

    // INT16_MIN is excluded here because abs(INT16_MIN)
    // cannot be represented as a positive int16_t.
    bool q_outside_symmetric_int16 = false;
    bool r_outside_symmetric_int16 = false;
};

inline int64_t magnitude(int64_t value) {
    return value < 0 ? -value : value;
}

inline bool syndrome_ok(const AppFrame& app) {
    for (unsigned check = 0; check < C; ++check) {
        unsigned parity = 0;

        for (unsigned e = params::rowPtr[check];
             e < params::rowPtr[check + 1]; ++e) {
            parity ^= (app[params::rowVar[e]] < 0);
        }

        if (parity != 0)
            return false;
    }
    return true;
}

inline AppFrame decode(
    const InputFrame& channel,
    unsigned sweeps = 6,
    Stats* stats = nullptr)
{
    if (sweeps > 6) throw std::invalid_argument("Maximum validated sweeps: 6");
    // Wide reference arithmetic: no implicit int16 wrap or saturation.
    std::array<int64_t, N> app{};
    std::array<int64_t, E> messages{};

    if (stats)
        *stats = Stats{};

    for (unsigned v = 0; v < N; ++v)
        app[v] = channel[v];

    if (stats) for (auto x : app)
        stats->max_abs_app = std::max(stats->max_abs_app, magnitude(x));

    for (unsigned sweep = 0; sweep < sweeps; ++sweep) {
        for (unsigned layer = 0; layer < Layers; ++layer) {
            const auto snapshot = app;
            auto updated = app;

            for (unsigned check = layer * Z;
                 check < (layer + 1) * Z; ++check) {
                const unsigned begin = params::rowPtr[check];
                const unsigned end = params::rowPtr[check + 1];

                std::array<int64_t, Degree> q{};
                int64_t min1 = std::numeric_limits<int64_t>::max();
                int64_t min2 = min1;
                bool sign_parity = false;

                // Pass 1: extrinsic values, two minima, sign parity.
                for (unsigned e = begin; e < end; ++e) {
                    const unsigned d = e - begin;
                    const unsigned v = params::rowVar[e];

                    q[d] = snapshot[v] - messages[e];
                    const int64_t mag = magnitude(q[d]);

                    if (mag < min1) {
                        min2 = min1;
                        min1 = mag;
                    } else if (mag < min2) {
                        min2 = mag;
                    }

                    sign_parity ^= (q[d] < 0);

                    if (stats) {
                        stats->max_abs_q =
                            std::max(stats->max_abs_q, mag);
                        stats->q_outside_symmetric_int16 |=
                            (mag > 32767);
                    }
                }

                // Pass 2: OMS messages, no cap512.
                for (unsigned e = begin; e < end; ++e) {
                    const unsigned d = e - begin;
                    const unsigned v = params::rowVar[e];

                    const int64_t selected =
                        magnitude(q[d]) == min1 ? min2 : min1;
                    const int64_t mag =
                        std::max<int64_t>(selected - Beta, 0);
                    const bool negative =
                        sign_parity ^ (q[d] < 0);
                    const int64_t new_r = negative ? -mag : mag;

                    const int64_t delta = new_r - messages[e];
                    if (stats) {
                        stats->max_abs_delta = std::max(stats->max_abs_delta, magnitude(delta));
                        // Cover a possible SIMD subtract-then-add evaluation too.
                        stats->max_abs_sub_then_add = std::max(
                            stats->max_abs_sub_then_add, magnitude(updated[v] - messages[e]));
                    }
                    updated[v] += delta;
                    if (stats) stats->max_abs_updated = std::max(
                        stats->max_abs_updated, magnitude(updated[v]));
                    messages[e] = new_r;

                    if (stats) {
                        stats->max_abs_r =
                            std::max(stats->max_abs_r, mag);
                        stats->r_outside_symmetric_int16 |=
                            (mag > 32767);
                    }
                }
            }

            app = updated;
            if (stats) for (auto x : app)
                stats->max_abs_app = std::max(stats->max_abs_app, magnitude(x));
        }
    }

    return app;
}

} // namespace ldpc_z32_wide_ref



