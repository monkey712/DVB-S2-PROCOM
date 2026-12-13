/*
# =============================================================================
# Date of creation : 26/10/2026
# Date of last modification : 11/11/2026
# Author : Nguyen THAN
# Description :
#   Intra-frame CCSDS (N=256, K=128, Z=32) protograph-layered OMS definitions,
#   32-lane circular rotation helpers, and scalar layered reference functions.
# =============================================================================
*/
#ifndef __LDPC_OMS_LAYERED_COMMON_HPP__
#define __LDPC_OMS_LAYERED_COMMON_HPP__

#include "ldpc_ccsds_sparse_params_z32.hpp"
#include "ldpc_onms_frame_simd_common.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>

namespace tc {
namespace aie {
namespace ldpc {
namespace layered {
namespace common {

static constexpr unsigned int kN = params::ccsds128::N;                   // 256
static constexpr unsigned int kK = params::ccsds128::K;                   // 128
static constexpr unsigned int kC = params::ccsds128::C;                   // 128
static constexpr unsigned int kE = params::ccsds128::E;                   // 1024
static constexpr unsigned int kBlockRows = 4;                             // 4 layers
static constexpr unsigned int kMacroCols = 8;                             // 8 columns
static constexpr unsigned int kCheckDegree = params::ccsds128::MAX_CHECK_DEGREE; // 8
static constexpr unsigned int kZ = 32;                                    // 32 lanes
static constexpr unsigned int kIterations = 6;                            // Fixed 6 sweeps
static constexpr int16_t kOmsOffset = 4;                                  // beta = 4 at scale 8 (no cap512)

static_assert(kBlockRows * kZ == kC, "4 layers x 32 lanes must equal 128 checks.");
static_assert(kMacroCols * kZ == kN, "8 columns x 32 lanes must equal 256 variable nodes.");
static_assert(kBlockRows * kCheckDegree * kZ == kE, "4 layers x 8 branches x 32 lanes must equal 1024 edges.");

struct ProtographBranch {
    uint8_t macroCol;
    uint8_t shift;
};

// CCSDS (256,128), Z=32 protograph branches: (column, shift) for 4 layers x 8 branches.
static constexpr ProtographBranch kProtograph[kBlockRows][kCheckDegree] = {
    {{0, 0},  {0, 31}, {1, 15}, {2, 25}, {3, 0},  {5, 20}, {6, 12}, {7, 0}},
    {{0, 28}, {1, 0},  {1, 30}, {2, 29}, {3, 24}, {4, 0},  {6, 1},  {7, 20}},
    {{0, 8},  {1, 0},  {2, 0},  {2, 28}, {3, 1},  {4, 29}, {5, 0},  {7, 21}},
    {{0, 18}, {1, 30}, {2, 0},  {3, 0},  {3, 30}, {4, 25}, {5, 26}, {6, 0}}
};

inline constexpr unsigned int frameOffset(const unsigned int frame) {
    return frame * kN;
}

inline constexpr unsigned int columnOffset(const unsigned int column) {
    return column * kZ;
}

inline constexpr unsigned int variableNodeIndex(const unsigned int column,
                                                const unsigned int lane) {
    return column * kZ + lane;
}

inline constexpr unsigned int frameVariableIndex(const unsigned int frame,
                                                 const unsigned int column,
                                                 const unsigned int lane) {
    return frame * kN + column * kZ + lane;
}

// Forward 32-lane circular rotation (variable domain -> check domain):
// to_check(x, s)[i] = x[(i + s) % 32]
inline void to_check(const int16_t x[kZ],
                     const unsigned int shift,
                     int16_t out[kZ]) {
    const unsigned int s = shift & (kZ - 1U);
    for (unsigned int i = 0; i < kZ; ++i) {
        out[i] = x[(i + s) & (kZ - 1U)];
    }
}

// Inverse 32-lane circular rotation (check domain -> variable domain):
// to_variable(x, s)[j] = x[(j + 32 - s) % 32]
inline void to_variable(const int16_t x[kZ],
                        const unsigned int shift,
                        int16_t out[kZ]) {
    const unsigned int s = shift & (kZ - 1U);
    for (unsigned int j = 0; j < kZ; ++j) {
        out[j] = x[(j + kZ - s) & (kZ - 1U)];
    }
}

inline int16_t offsetMagnitudeOmsScalar(const int16_t value) {
    const int32_t adjusted = static_cast<int32_t>(value) - static_cast<int32_t>(kOmsOffset);
    return static_cast<int16_t>(adjusted > 0 ? adjusted : 0);
}

// Isolated narrowing point from wide accumulator to int16_t state.
// NOTE: The wide reference has no APP/C2V clipping (APP_clip=none, C2V_clip=none)
// and exceeds int16_t at high SNR (4 dB max_APP=89108, 6 dB max_APP=180503).
// No new saturation/clipping policy is invented here; values within [-32767, 32767]
// match the wide reference bit-for-bit.
inline int16_t narrowWideToInt16(const int32_t value) {
    return static_cast<int16_t>(value);
}

inline bool verifyProtographAgainstSparseParams() {
    for (unsigned int b = 0; b < kBlockRows; ++b) {
        for (unsigned int i = 0; i < kZ; ++i) {
            uint16_t derived[kCheckDegree];
            for (unsigned int d = 0; d < kCheckDegree; ++d) {
                const auto& branch = kProtograph[b][d];
                derived[d] = static_cast<uint16_t>(
                    branch.macroCol * kZ + ((i + branch.shift) % kZ));
            }
            std::sort(derived, derived + kCheckDegree);
            const unsigned int check = b * kZ + i;
            for (unsigned int d = 0; d < kCheckDegree; ++d) {
                if (derived[d] != params::ccsds128::rowVar[check * kCheckDegree + d]) {
                    return false;
                }
            }
        }
    }
    return true;
}

inline void updateBlockRowScalar(
    const unsigned int b,
    int16_t app[kMacroCols][kZ],
    int16_t c2v[kBlockRows][kCheckDegree][kZ]) {

    int16_t snapshot[kMacroCols][kZ];
    int32_t updated[kMacroCols][kZ];
    for (unsigned int c = 0; c < kMacroCols; ++c) {
        for (unsigned int j = 0; j < kZ; ++j) {
            snapshot[c][j] = app[c][j];
            updated[c][j] = static_cast<int32_t>(snapshot[c][j]);
        }
    }

    int16_t q[kCheckDegree][kZ];
    int16_t min1[kZ];
    int16_t min2[kZ];
    bool signParityBits[kZ];

    for (unsigned int i = 0; i < kZ; ++i) {
        min1[i] = std::numeric_limits<int16_t>::max();
        min2[i] = std::numeric_limits<int16_t>::max();
        signParityBits[i] = false;
    }

    // Pass 1: Read layer-start APP snapshot, rotate to check domain, subtract old C2V,
    // and reduce min1, min2 (preserving duplicate minima), and sign parity across 8 branches.
    for (unsigned int d = 0; d < kCheckDegree; ++d) {
        const unsigned int col = kProtograph[b][d].macroCol;
        const unsigned int shift = kProtograph[b][d].shift;
        int16_t rotatedApp[kZ];
        to_check(snapshot[col], shift, rotatedApp);

        for (unsigned int i = 0; i < kZ; ++i) {
            q[d][i] = narrowWideToInt16(
                static_cast<int32_t>(rotatedApp[i]) - static_cast<int32_t>(c2v[b][d][i]));
            const int16_t magnitude = flooding::common::absLlrScalar(q[d][i]);
            if (magnitude < min1[i]) {
                min2[i] = min1[i];
                min1[i] = magnitude;
            } else if (magnitude < min2[i]) {
                min2[i] = magnitude;
            }
            if (q[d][i] < 0) {
                signParityBits[i] = !signParityBits[i];
            }
        }
    }

    // Pass 2: Compute new C2V messages (OMS offset beta=4, NO cap512),
    // delta = new_R - R_old, and accumulate to_variable(delta, shift) into updated[col].
    for (unsigned int d = 0; d < kCheckDegree; ++d) {
        const unsigned int col = kProtograph[b][d].macroCol;
        const unsigned int shift = kProtograph[b][d].shift;
        int16_t deltaCheck[kZ];
        int16_t deltaVar[kZ];

        for (unsigned int i = 0; i < kZ; ++i) {
            const int16_t magnitude = flooding::common::absLlrScalar(q[d][i]);
            const int16_t rawMin = (magnitude == min1[i]) ? min2[i] : min1[i];
            const int16_t selected = offsetMagnitudeOmsScalar(rawMin);
            const bool negative = signParityBits[i] != (q[d][i] < 0);
            const int16_t newR = negative ? static_cast<int16_t>(-selected) : selected;
            deltaCheck[i] = narrowWideToInt16(
                static_cast<int32_t>(newR) - static_cast<int32_t>(c2v[b][d][i]));
            c2v[b][d][i] = newR;
        }

        to_variable(deltaCheck, shift, deltaVar);
        for (unsigned int j = 0; j < kZ; ++j) {
            updated[col][j] += static_cast<int32_t>(deltaVar[j]);
        }
    }

    // Commit updated layer state back to APP (untouched column remains equal to snapshot).
    for (unsigned int c = 0; c < kMacroCols; ++c) {
        for (unsigned int j = 0; j < kZ; ++j) {
            app[c][j] = narrowWideToInt16(updated[c][j]);
        }
    }
}

inline void decodeFrameLayeredScalar(
    const int16_t channel[kN],
    int16_t posteriors[kN],
    const unsigned int numSweeps = kIterations) {

    int16_t app[kMacroCols][kZ];
    int16_t c2v[kBlockRows][kCheckDegree][kZ] = {{{0}}};

    for (unsigned int c = 0; c < kMacroCols; ++c) {
        for (unsigned int j = 0; j < kZ; ++j) {
            app[c][j] = channel[variableNodeIndex(c, j)];
        }
    }

    for (unsigned int sweep = 0; sweep < numSweeps; ++sweep) {
        for (unsigned int b = 0; b < kBlockRows; ++b) {
            updateBlockRowScalar(b, app, c2v);
        }
    }

    for (unsigned int c = 0; c < kMacroCols; ++c) {
        for (unsigned int j = 0; j < kZ; ++j) {
            posteriors[variableNodeIndex(c, j)] = app[c][j];
        }
    }
}

inline bool checkSyndromeScalar(const int16_t posteriors[kN]) {
    for (unsigned int check = 0; check < kC; ++check) {
        unsigned int parity = 0;
        for (unsigned int d = 0; d < kCheckDegree; ++d) {
            const unsigned int node = params::ccsds128::rowVar[check * kCheckDegree + d];
            parity ^= (posteriors[node] < 0 ? 1U : 0U);
        }
        if (parity != 0) {
            return false;
        }
    }
    return true;
}

} // namespace common
} // namespace layered
} // namespace ldpc
} // namespace aie
} // namespace tc

#endif // __LDPC_OMS_LAYERED_COMMON_HPP__
