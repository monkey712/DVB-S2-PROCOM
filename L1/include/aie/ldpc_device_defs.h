/*
# =============================================================================
# Date of creation : 27/05/2026
# Date of last modification : 28/08/2026
# Author : Nguyen THAN
# Description :
# - AIE1 and AIE-ML v2 target constants and inline attributes.
# =============================================================================
*/

#ifndef __LDPC_DEVICE_DEFS_H__
#define __LDPC_DEVICE_DEFS_H__

#include <cstdint>
#include <type_traits>
#include <limits>

//Inline controll

#ifndef INLINE_DECL
#define INLINE_DECL inline __attribute__((always_inline))
#endif

#ifndef NOINLINE_DECL
#define NOINLINE_DECL inline __attribute__((noinline))
#endif

// Use the architecture selected by the Vitis compiler/platform.
#ifndef __AIE_ARCH__
    #error "__AIE_ARCH__ is not defined. Compile with the Vitis AI Engine toolchain."
#endif

#define __LDPC_AIE_ARCH__               __AIE_ARCH__

#if (__AIE_ARCH__ == 22)
#define __LDPC_TARGET_DEVICE_VEK385__   1
#define __LDPC_TARGET_AIE_ML_V2__       1
#define __LDPC_DATA_MEM_BYTES__        65536
#define __LDPC_ALIGN_BYTE_SIZE__       64
#define __LDPC_MIN_READ_WRITE_BITS__   256
#define __LDPC_MAX_READ_WRITE_BITS__   512
#define __LDPC_STREAMS_PER_TILE__      1
#define __LDPC_SUPPORTS_ACC32__        1
#define __LDPC_SUPPORTS_ACC64__        1
#define __LDPC_SUPPORTS_ACC48__        0 // Native accumulator widths are 32/64.
#define __LDPC_SUPPORTS_ACC80__        0
#elif (__AIE_ARCH__ == 10)
#define __LDPC_TARGET_DEVICE_VCK190__   1
#define __LDPC_TARGET_AIE1__            1
#define __LDPC_DATA_MEM_BYTES__         32768
#define __LDPC_ALIGN_BYTE_SIZE__        32
#define __LDPC_MIN_READ_WRITE_BITS__    __LDPC_MIN_REGSIZE_BITS__
#define __LDPC_MAX_READ_WRITE_BITS__    256
#define __LDPC_STREAMS_PER_TILE__       2
#define __LDPC_SUPPORTS_ACC48__         1
#define __LDPC_SUPPORTS_ACC80__         1
#else
    #error "Unsupported LDPC target. Expected AIE1 (10) or AIE-ML v2 (22)."
#endif

// Logical vector sizes supported through the AI Engine API.
#define __LDPC_MIN_REGSIZE_BITS__       128
#define __LDPC_V_REGSIZE_BITS__         128
#define __LDPC_W_REGSIZE_BITS__         256
#define __LDPC_X_REGSIZE_BITS__         512
#define __LDPC_Y_REGSIZE_BITS__         1024

#define __LDPC_SUPPORTS_INT16__         1
#define __LDPC_SUPPORTS_V8INT16__       1
#define __LDPC_SUPPORTS_V16INT16__      1

//Fixed-point scaling

#define __LDPC_MAX_SHIFT__              62

//Vector lane helper
template <typename T>
INLINE_DECL constexpr unsigned int fnLdpcVectorLanes128b() {
    return (__LDPC_V_REGSIZE_BITS__ / 8) / sizeof(T);
}

template <typename T>
INLINE_DECL constexpr unsigned int fnLdpcVectorLanes256b() {
    return (__LDPC_W_REGSIZE_BITS__ / 8) / sizeof(T);
}

template <typename T>
INLINE_DECL constexpr unsigned int fnLdpcVectorLanes512b() {
    return (__LDPC_X_REGSIZE_BITS__ / 8) / sizeof(T);
}   

template <typename T>
INLINE_DECL constexpr unsigned int fnLdpcVectorLanes1024b() {
    return (__LDPC_Y_REGSIZE_BITS__ / 8) / sizeof(T);
}   

#endif // __LDPC_DEVICE_DEFS_H__
