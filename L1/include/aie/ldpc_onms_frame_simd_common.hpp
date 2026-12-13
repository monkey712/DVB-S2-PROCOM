/*
# =============================================================================
# Date of creation : 20/07/2026
# Date of last modification : 28/08/2026
# Author : Nguyen THAN
# Description :
#   - Shared CCSDS64 dimensions, six-iteration setting, F16/F32 layouts, saturation, OMS/NMS rules, and scalar helper expressions.
#   - Every LLR and message is a signed 16-bit fixed-point value.
# =============================================================================
*/
#ifndef __LDPC_ONMS_FRAME_SIMD_COMMON_HPP__
#define __LDPC_ONMS_FRAME_SIMD_COMMON_HPP__

#include "ldpc_ccsds_sparse_params.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace tc {
namespace aie {
namespace ldpc {
namespace flooding {
namespace common {

using llr_type = int16_t;

static constexpr unsigned int kN = 128;
static constexpr unsigned int kK = 64;
static constexpr unsigned int kC = 64;
static constexpr unsigned int kE = 512;
static constexpr unsigned int kCheckDegree = 8;
static constexpr unsigned int kIterations = 6;
static constexpr unsigned int kNormNumerator = 6;
static constexpr unsigned int kNormDenominator = 8;
static constexpr double kLlrScale = 8.0;
static constexpr double kOmsOffsetReal = 0.5;
static constexpr int16_t kOmsOffsetHalf = 4;
static constexpr int kAppSaturation = 4096;

enum class MinSumRule : unsigned int {
    Nms6Over8 = 0,
    OmsOffsetHalf = 1
};

#ifndef LDPC_FRAME_SIMD_MIN_SUM_RULE
#define LDPC_FRAME_SIMD_MIN_SUM_RULE 0
#endif

static_assert(LDPC_FRAME_SIMD_MIN_SUM_RULE == 0 ||
                  LDPC_FRAME_SIMD_MIN_SUM_RULE == 1,
              "LDPC_FRAME_SIMD_MIN_SUM_RULE must select NMS(0) or OMS(1).");
static constexpr MinSumRule kConfiguredMinSumRule =
    LDPC_FRAME_SIMD_MIN_SUM_RULE == 0
        ? MinSumRule::Nms6Over8
        : MinSumRule::OmsOffsetHalf;

static_assert(sizeof(llr_type) == 2, "Frame-SIMD decoders require int16_t LLRs.");
static_assert(kN == params::ccsds64::N && kK == params::ccsds64::K &&
                  kC == params::ccsds64::C && kE == params::ccsds64::E,
              "Frame-SIMD decoders are fixed to the CCSDS (128,64) graph.");
static_assert(kC * kCheckDegree == kE,
              "Every CCSDS64 edge must occur in one degree-8 check.");
static_assert(kNormNumerator < kNormDenominator,
              "Normalization must not amplify a magnitude.");
static_assert(kAppSaturation <= std::numeric_limits<llr_type>::max(),
              "APP saturation must fit the stored LLR type.");
static_assert(kN <= std::numeric_limits<unsigned int>::max() / 32,
              "Node row index multiplication must not overflow.");
static_assert(kE <= std::numeric_limits<unsigned int>::max() / 32,
              "Edge row index multiplication must not overflow.");

template <unsigned int FrameBatch, unsigned int RowAlignment>
struct Layout {
    static constexpr unsigned int kFrameBatch = FrameBatch;
    static constexpr unsigned int kRowBytes =
        FrameBatch * sizeof(llr_type);
    static constexpr unsigned int kInputVSize = kN * FrameBatch;
    static constexpr unsigned int kOutputVSize = kN * FrameBatch;
    static constexpr unsigned int kMessageVSize = kE * FrameBatch;
    static constexpr unsigned int kInputBytes =
        kInputVSize * sizeof(llr_type);
    static constexpr unsigned int kOutputBytes =
        kOutputVSize * sizeof(llr_type);
    static constexpr unsigned int kMessageBytes =
        kMessageVSize * sizeof(llr_type);
    static constexpr unsigned int kLogicalMainStateBytes =
        kInputBytes + kOutputBytes + kMessageBytes;
    static constexpr unsigned int kMetadataVSize = 0;
    static constexpr unsigned int kRowAlignment = RowAlignment;

    static_assert(kRowBytes == RowAlignment,
                  "A frame-SIMD logical row must have its requested alignment.");
    static_assert(kInputVSize == kOutputVSize,
                  "Input and APP contain one row for every variable node.");
    static_assert(kMessageVSize == kE * FrameBatch,
                  "Message state contains exactly one row per edge.");
    static_assert(kMetadataVSize == 0,
                  "Syndrome and early-stop metadata are intentionally absent.");
    static_assert(kInputBytes + kOutputBytes >= kInputBytes,
                  "Input/output size arithmetic must not overflow.");
    static_assert(kLogicalMainStateBytes >= kMessageBytes,
                  "Main-state size arithmetic must not overflow.");

    static constexpr unsigned int rowOffset(const unsigned int row) {
        return row * FrameBatch;
    }
};

using F16Layout = Layout<16, 32>;
using F32Layout = Layout<32, 64>;

static_assert(F16Layout::kRowBytes == 32, "F16 row must be one W256.");
static_assert(F16Layout::kInputBytes == 4096, "Unexpected F16 input size.");
static_assert(F16Layout::kOutputBytes == 4096, "Unexpected F16 output size.");
static_assert(F16Layout::kMessageBytes == 16384,
              "Unexpected F16 message-state size.");
static_assert(F16Layout::kLogicalMainStateBytes == 24576,
              "Unexpected F16 main-state size.");

static_assert(F32Layout::kRowBytes == 64, "F32 row must be one logical X512.");
static_assert(F32Layout::kInputBytes == 8192, "Unexpected F32 input size.");
static_assert(F32Layout::kOutputBytes == 8192, "Unexpected F32 output size.");
static_assert(F32Layout::kMessageBytes == 32768,
              "Unexpected F32 message-state size.");
static_assert(F32Layout::kLogicalMainStateBytes == 49152,
              "Unexpected F32 main-state size.");

inline int16_t clampAppScalar(const int32_t value) {
    const int32_t high = kAppSaturation;
    const int32_t low = -kAppSaturation;
    return static_cast<int16_t>(value > high ? high : (value < low ? low : value));
}

inline int16_t absLlrScalar(const int16_t value) {
    // q is APP minus a normalized message and cannot reach INT16_MIN under
    // the fixed common configuration.  Widening keeps the helper defined even
    // for an adversarial host test.
    const int32_t wide = value;
    const int32_t magnitude = wide < 0 ? -wide : wide;
    return static_cast<int16_t>(
        magnitude > std::numeric_limits<int16_t>::max()
            ? std::numeric_limits<int16_t>::max()
            : magnitude);
}

inline int16_t normalizeMagnitudeScalar(const int16_t value) {
    // Exact selected Phase-8 6/8 semantics: floor(v/2) + floor(v/4).
    // Magnitudes are non-negative, so both shifts are defined.
    const uint16_t magnitude = static_cast<uint16_t>(value);
    return static_cast<int16_t>((magnitude >> 1) + (magnitude >> 2));
}

inline int16_t offsetMagnitudeScalar(const int16_t value) {
    // beta=0.5 is exactly four stored LLR units at scale 8.
    const int32_t adjusted =
        static_cast<int32_t>(value) - static_cast<int32_t>(kOmsOffsetHalf);
    return static_cast<int16_t>(adjusted > 0 ? adjusted : 0);
}

template <MinSumRule Rule>
inline int16_t correctMagnitudeScalar(const int16_t value) {
    static_assert(Rule == MinSumRule::Nms6Over8 ||
                      Rule == MinSumRule::OmsOffsetHalf,
                  "Unsupported Min-Sum correction rule.");
    if constexpr (Rule == MinSumRule::Nms6Over8) {
        return normalizeMagnitudeScalar(value);
    } else {
        return offsetMagnitudeScalar(value);
    }
}

} // namespace common
} // namespace flooding
} // namespace ldpc
} // namespace aie
} // namespace tc

#endif
