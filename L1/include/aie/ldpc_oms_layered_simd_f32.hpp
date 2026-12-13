#ifndef __LDPC_OMS_LAYERED_SIMD_F32_HPP__
#define __LDPC_OMS_LAYERED_SIMD_F32_HPP__

#include "ldpc_device_defs.h"
#include "ldpc_oms_layered_common.hpp"

#include <adf.h>
#include <aie_api/aie.hpp>
#include <cstdint>
#include <limits>

static_assert(__LDPC_AIE_ARCH__ == 22,
              "F32 requires the AIE-ML v2 compiler target.");

#ifndef LDPC_Z32_FRAME_BATCH
#define LDPC_Z32_FRAME_BATCH 32
#endif

namespace tc {
namespace aie {
namespace ldpc {
namespace layered {

class ldpc_oms_layered_simd_f32 {
   public:
    // Batch size (number of independent N=256 frames per kernel invocation)
    // is decoupled from SIMD vector lane width (kVecLanes = Z = 32).
    static constexpr unsigned int kFrameBatch = LDPC_Z32_FRAME_BATCH;
    static constexpr unsigned int kVecLanes = common::kZ;                         // 32 lanes
    static constexpr unsigned int kFrameVSize = common::kN;                       // 256 LLRs / frame
    static constexpr unsigned int kInputVSize = kFrameBatch * kFrameVSize;        // 16 * 256 = 4096 LLRs
    static constexpr unsigned int kOutputVSize = kFrameBatch * kFrameVSize;       // 16 * 256 = 4096 LLRs
    static constexpr unsigned int kAppVSize = common::kMacroCols * kVecLanes;     // 8 * 32 = 256 LLRs
    static constexpr unsigned int kMessageVSize =
        common::kBlockRows * common::kCheckDegree * kVecLanes;                    // 4 * 8 * 32 = 1024 LLRs

    static_assert(kVecLanes == 32, "Intra-frame Z=32 SIMD requires 32 lanes per vector.");
    static_assert(kAppVSize == common::kN, "Per-frame APP state must hold 8x32 = 256 LLRs.");
    static_assert(kMessageVSize == common::kE, "Per-frame C2V state must hold 4x8x32 = 1024 edges.");

    static void registerKernelClass() {
        REGISTER_FUNCTION(ldpc_oms_layered_simd_f32::run);
    }

    void run(adf::input_circular_buffer<
                 int16_t,
                 adf::extents<adf::inherited_extent>,
                 adf::margin<0>>& input,
             adf::output_circular_buffer<int16_t>& output);

   private:
    static constexpr unsigned int appOffset(const unsigned int c) {
        return c * kVecLanes;
    }

    static constexpr unsigned int c2vOffset(const unsigned int b,
                                            const unsigned int d) {
        return (b * common::kCheckDegree + d) * kVecLanes;
    }

#if defined(__AIENGINE__)
    using vec32 = ::aie::vector<int16_t, 32>;

    // Full 32-lane circular rotation (variable domain -> check domain):
    // to_check(x, s)[i] = x[(i + s) % 32]
    template <unsigned int Shift>
    static INLINE_DECL vec32 to_check(const vec32 value) {
        static_assert(Shift < kVecLanes, "Shift must be in 0..31.");
        if constexpr (Shift == 0U) {
            return value;
        } else {
            return ::aie::shuffle_down_rotate(value, Shift);
        }
    }

    static INLINE_DECL vec32 to_check(const vec32 value,
                                      const unsigned int shift) {
        const unsigned int s = shift & (kVecLanes - 1U);
        if (s == 0U) {
            return value;
        }
        return ::aie::shuffle_down_rotate(value, s);
    }

    // Full 32-lane inverse circular rotation (check domain -> variable domain):
    // to_variable(x, s)[j] = x[(j + 32 - s) % 32]
    template <unsigned int Shift>
    static INLINE_DECL vec32 to_variable(const vec32 value) {
        static_assert(Shift < kVecLanes, "Shift must be in 0..31.");
        if constexpr (Shift == 0U) {
            return value;
        } else {
            constexpr unsigned int kInvShift = (kVecLanes - Shift) % kVecLanes;
            return ::aie::shuffle_down_rotate(value, kInvShift);
        }
    }

    static INLINE_DECL vec32 to_variable(const vec32 value,
                                         const unsigned int shift) {
        const unsigned int invShift = (kVecLanes - (shift & (kVecLanes - 1U))) & (kVecLanes - 1U);
        if (invShift == 0U) {
            return value;
        }
        return ::aie::shuffle_down_rotate(value, invShift);
    }

    // OMS offset correction (beta = 4 at LLR scale 8, NO cap512):
    // max(value - 4, 0)
    static INLINE_DECL vec32 correctOmsX512(const vec32 value) {
        const vec32 offset = ::aie::broadcast<int16_t, 32>(common::kOmsOffset);
        const vec32 zero = ::aie::zeros<int16_t, 32>();
        return ::aie::max(::aie::sub(value, offset), zero);
    }

    NOINLINE_DECL void updateBlockRowSimd(const unsigned int b) {
        const vec32 infinity =
            ::aie::broadcast<int16_t, 32>(std::numeric_limits<int16_t>::max());

        vec32 min1 = infinity;
        vec32 min2 = infinity;
        uint32_t signParityBits = 0;

        // Pass 1: Read layer-start APP snapshot from m_app[col], rotate all 32 lanes
        // to check domain via to_check, subtract old C2V, store q, and reduce min1/min2/signs.
        // Because m_app is NOT written during Pass 1, both branches of the double-circulant
        // column (col == b) read the identical layer-start APP snapshot.
        for (unsigned int d = 0; d < common::kCheckDegree; ++d)
            chess_unroll_loop(1) {
                const unsigned int col = common::kProtograph[b][d].macroCol;
                const unsigned int shift = common::kProtograph[b][d].shift;

                const vec32 snapshotCol = ::aie::load_v<32>(&m_app[appOffset(col)]);
                const vec32 alignedApp = to_check(snapshotCol, shift);
                const vec32 oldR = ::aie::load_v<32>(&m_c2v[c2vOffset(b, d)]);

                const vec32 q = ::aie::sub(alignedApp, oldR);
                ::aie::store_v(&m_qScratch[d * kVecLanes], q);

                const vec32 magnitude = ::aie::abs(q);
                const vec32 oldMin1 = min1;
                min1 = ::aie::min(oldMin1, magnitude);
                min2 = ::aie::min(::aie::max(oldMin1, magnitude), min2);
                signParityBits ^= ::aie::lt(q, int16_t{0}).to_uint32();
            }

        const vec32 correctedMin1 = correctOmsX512(min1);
        const vec32 correctedMin2 = correctOmsX512(min2);

        // Pass 2: Compute newR (OMS without cap512), compute delta = newR - oldR,
        // store newR to m_c2v, rotate delta back via to_variable, and accumulate
        // into m_app[col] (which starts Pass 2 equal to the layer-start snapshot).
        // Untouched columns are never modified and remain equal to snapshot.
        for (unsigned int d = 0; d < common::kCheckDegree; ++d)
            chess_unroll_loop(1) {
                const unsigned int col = common::kProtograph[b][d].macroCol;
                const unsigned int shift = common::kProtograph[b][d].shift;

                const vec32 q = ::aie::load_v<32>(&m_qScratch[d * kVecLanes]);
                const vec32 oldR = ::aie::load_v<32>(&m_c2v[c2vOffset(b, d)]);

                const auto useFirst = ::aie::neq(::aie::abs(q), min1);
                const vec32 selected = ::aie::select(correctedMin2, correctedMin1, useFirst);
                const uint32_t outputSigns =
                    signParityBits ^ ::aie::lt(q, int16_t{0}).to_uint32();
                const vec32 newR = ::aie::select(
                    selected, ::aie::neg(selected), ::aie::mask<32>::from_uint32(outputSigns));

                ::aie::store_v(&m_c2v[c2vOffset(b, d)], newR);

                const vec32 delta = ::aie::sub(newR, oldR);
                const vec32 deltaVar = to_variable(delta, shift);
                const vec32 currentApp = ::aie::load_v<32>(&m_app[appOffset(col)]);
                const vec32 updatedApp = ::aie::add(currentApp, deltaVar);
                ::aie::store_v(&m_app[appOffset(col)], updatedApp);
            }
    }

    void initFrameState(const int16_t* __restrict frameIn) {
        // Frame-major input: frameIn[column * 32 + lane] -> m_app[column * 32 + lane]
        for (unsigned int c = 0; c < common::kMacroCols; ++c) {
            const vec32 inVec = ::aie::load_v<32>(&frameIn[common::columnOffset(c)]);
            ::aie::store_v(&m_app[appOffset(c)], inVec);
        }

        // Reset C2V messages to zero at the start of each frame.
        const vec32 zero = ::aie::zeros<int16_t, 32>();
        for (unsigned int b = 0; b < common::kBlockRows; ++b) {
            for (unsigned int d = 0; d < common::kCheckDegree; ++d) {
                ::aie::store_v(&m_c2v[c2vOffset(b, d)], zero);
            }
        }
    }

    void storeFrameOutput(int16_t* __restrict frameOut) const {
        // Frame-major output: m_app[column * 32 + lane] -> frameOut[column * 32 + lane]
        for (unsigned int c = 0; c < common::kMacroCols; ++c) {
            const vec32 outVec = ::aie::load_v<32>(&m_app[appOffset(c)]);
            ::aie::store_v(&frameOut[common::columnOffset(c)], outVec);
        }
    }
#endif

    alignas(64) int16_t m_app[kAppVSize];
    alignas(64) int16_t m_c2v[kMessageVSize];
    alignas(64) int16_t m_qScratch[common::kCheckDegree * kVecLanes];
};

} // namespace layered
} // namespace ldpc
} // namespace aie
} // namespace tc

#endif // __LDPC_OMS_LAYERED_SIMD_F32_HPP__
