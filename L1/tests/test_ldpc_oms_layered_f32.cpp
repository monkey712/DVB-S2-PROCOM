#include "ldpc_oms_layered_common.hpp"
#include "ldpc_oms_layered_z32_wide_reference.hpp"
#include "ccsds_z32_test_encoder.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace tc::aie::ldpc;

namespace {

void require(const bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

void verifySameAsWideReference(const ldpc_z32_wide_ref::InputFrame& in,
                               const unsigned int sweeps) {
    ldpc_z32_wide_ref::Stats stats{};
    const auto wideApp = ldpc_z32_wide_ref::decode(in, sweeps, &stats);
    const int64_t peak = std::max({
        stats.max_abs_app,
        stats.max_abs_q,
        stats.max_abs_r,
        stats.max_abs_updated,
        stats.max_abs_delta,
        stats.max_abs_sub_then_add
    });
    require(peak <= 32767,
            "Test vector unexpectedly exceeded int16 range: peak=" + std::to_string(peak));

    int16_t posteriors[layered::common::kN] = {};
    layered::common::decodeFrameLayeredScalar(in.data(), posteriors, sweeps);
    for (unsigned int v = 0; v < layered::common::kN; ++v) {
        require(static_cast<int64_t>(posteriors[v]) == wideApp[v],
                "Mismatch between Z=32 layered scalar implementation and wide reference at v=" +
                    std::to_string(v));
    }
    require(layered::common::checkSyndromeScalar(posteriors) ==
                ldpc_z32_wide_ref::syndrome_ok(wideApp),
            "Syndrome mismatch against wide reference");
}

} // namespace

int main() {
    // 1. Verify that kProtograph[4][8] matches all 1024 edges of CCSDS (256,128), Z=32
    require(layered::common::verifyProtographAgainstSparseParams(),
            "Protograph table does not match ccsds128::rowVar");
    std::cout << "[layered-z32-host] PASS protograph_table_verification (1024/1024 edges match)\n";

    // 2. Verify full 32-lane rotation helpers to_check and to_variable
    int16_t laneVec[layered::common::kZ];
    int16_t rotated[layered::common::kZ];
    int16_t restored[layered::common::kZ];
    for (unsigned int i = 0; i < layered::common::kZ; ++i) {
        laneVec[i] = static_cast<int16_t>(100 + i);
    }
    for (unsigned int shift = 0; shift < layered::common::kZ; ++shift) {
        layered::common::to_check(laneVec, shift, rotated);
        for (unsigned int i = 0; i < layered::common::kZ; ++i) {
            require(rotated[i] == laneVec[(i + shift) % 32U],
                    "to_check(x, s)[i] != x[(i + s) % 32]");
        }
        layered::common::to_variable(rotated, shift, restored);
        for (unsigned int j = 0; j < layered::common::kZ; ++j) {
            require(restored[j] == rotated[(j + 32U - shift) % 32U],
                    "to_variable(x, s)[j] != x[(j + 32 - s) % 32]");
            require(restored[j] == laneVec[j],
                    "to_variable(to_check(x, s), s) != x");
        }
    }
    std::cout << "[layered-z32-host] PASS circular_shift_32lane_roundtrip (Z=32)\n";

    // 3. Verify 0-sweep identity, clean all-zero, clean non-zero, and 256 single-error checks
    // Use amplitude +/-10 so 6 sweeps without APP/C2V clipping stay within int16_t (<= 32767)
    // and verify bit-exact equivalence against ldpc_z32_wide_ref::decode.
    ldpc_z32_wide_ref::InputFrame x{};
    x[0] = 5000;
    x[1] = -5000;
    verifySameAsWideReference(x, 0);

    constexpr int16_t kInRangeCleanAmplitude = 10;
    x.fill(kInRangeCleanAmplitude);
    verifySameAsWideReference(x, layered::common::kIterations);

    ccsds_z32_test::Info u{};
    for (unsigned int i = 0; i < layered::common::kK; ++i) {
        u[i] = ((i * 17U + i / 3U + 5U) % 11U) < 5U;
    }
    const auto tx = ccsds_z32_test::encode(u);
    for (unsigned int v = 0; v < layered::common::kN; ++v) {
        x[v] = tx[v] ? -kInRangeCleanAmplitude : kInRangeCleanAmplitude;
    }
    verifySameAsWideReference(x, layered::common::kIterations);

    for (unsigned int pos = 0; pos < layered::common::kN; ++pos) {
        auto noisy = x;
        noisy[pos] = static_cast<int16_t>(-noisy[pos]);
        verifySameAsWideReference(noisy, layered::common::kIterations);
        int16_t posteriors[layered::common::kN] = {};
        layered::common::decodeFrameLayeredScalar(
            noisy.data(), posteriors, layered::common::kIterations);
        require(layered::common::checkSyndromeScalar(posteriors),
                "Single-error syndrome check failed");
    }
    std::cout << "[layered-z32-host] PASS wide_ref_equivalence (0-sweep, clean, 256 single-error)\n";

    // 4. Verify the fixed reference dataset, independent of generated results.
    const std::filesystem::path datasetDir = "data/reference/z32_fixed6";
    if (std::filesystem::exists(datasetDir / "input_frame_major.txt") &&
        std::filesystem::exists(datasetDir / "expected_app_i64.txt")) {
        std::ifstream inFile(datasetDir / "input_frame_major.txt");
        std::ifstream refFile(datasetDir / "expected_app_i64.txt");
        require(bool(inFile) && bool(refFile), "Cannot open exported dataset files");

        constexpr unsigned int kTotalFrames = 1024; // 4 SNR points x 256 frames
        unsigned int inRangeFrames = 0;
        unsigned int inRangeExactMatches = 0;
        unsigned int i16ExceededFrames = 0;

        for (unsigned int f = 0; f < kTotalFrames; ++f) {
            ldpc_z32_wide_ref::InputFrame frameIn{};
            ldpc_z32_wide_ref::AppFrame expectedApp{};
            for (unsigned int v = 0; v < layered::common::kN; ++v) {
                int32_t rawIn = 0;
                inFile >> rawIn;
                frameIn[v] = static_cast<int16_t>(rawIn);
                refFile >> expectedApp[v];
            }

            ldpc_z32_wide_ref::Stats stats{};
            const auto wideCheck =
                ldpc_z32_wide_ref::decode(frameIn, layered::common::kIterations, &stats);
            require(wideCheck == expectedApp, "Dataset golden mismatch vs wide reference");

            const int64_t peak = std::max({
                stats.max_abs_app,
                stats.max_abs_q,
                stats.max_abs_r,
                stats.max_abs_updated,
                stats.max_abs_delta,
                stats.max_abs_sub_then_add
            });

            if (peak <= 32767) {
                ++inRangeFrames;
                int16_t posteriors[layered::common::kN] = {};
                layered::common::decodeFrameLayeredScalar(
                    frameIn.data(), posteriors, layered::common::kIterations);
                bool exact = true;
                for (unsigned int v = 0; v < layered::common::kN; ++v) {
                    if (static_cast<int64_t>(posteriors[v]) != expectedApp[v]) {
                        exact = false;
                        break;
                    }
                }
                if (exact) {
                    ++inRangeExactMatches;
                }
            } else {
                ++i16ExceededFrames;
            }
        }

        require(inRangeFrames == 576 && inRangeExactMatches == 576 && i16ExceededFrames == 448,
                "Unexpected in-range / i16-exceeded frame counts on z32_fixed6 dataset");
        std::cout << "[layered-z32-host] PASS dataset_z32_fixed6_verification "
                  << "(in_range_exact=" << inRangeExactMatches << "/" << inRangeFrames
                  << ", i16_exceeded_skipped=" << i16ExceededFrames << ")\n";
    }

    return 0;
}
