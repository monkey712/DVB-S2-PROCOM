/*
# =============================================================================
# Date of last modification : 28/08/2026
# Author : Nguyen THAN
# Description :
#   -   Common ADF/PLIO defaults, with optional generated test-configuration overrides. 
# =============================================================================
*/

#pragma once

#include <adf.h>
#include <cstdint>

#if __has_include("ldpc_test_config.hpp")
#include "ldpc_test_config.hpp"
#endif

#ifndef NUM_ITER
#define NUM_ITER 1
#endif

#ifndef LDPC_INPUT_FILE
#define LDPC_INPUT_FILE  "data/input_llr.csv"
#endif

#ifndef LDPC_OUTPUT_FILE
#define LDPC_OUTPUT_FILE "data/output_bits.csv"
#endif

#ifndef LDPC_SOFT_OUTPUT_FILE
#define LDPC_SOFT_OUTPUT_FILE "data/output_llr.csv"
#endif

#ifndef LDPC_PLIO_WIDTH
#define LDPC_PLIO_WIDTH adf::plio_32_bits
#endif
