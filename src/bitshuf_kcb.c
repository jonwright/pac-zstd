/*
 * Wrapper selecting AArch64 NEON bitshuffle (bitshuf_neon.h) on arm64 while
 * keeping the upstream kcb submodule untouched for all other architectures.
 *
 * SPDX-License-Identifier: MIT
 */
#if defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
#include "../third_party/kcb/src/bitshuffle.h"
#include "bitshuf_neon.h"

int bitshuf_encode_block(char *restrict out, const char *restrict in, char *restrict scratch,
                         size_t size, size_t elem_size) {
    return bitshuf_encode_block_neon(out, in, scratch, size, elem_size);
}

int bitshuf_decode_block(char *restrict out, const char *restrict in, char *restrict scratch,
                         size_t size, size_t elem_size) {
    return bitshuf_decode_block_neon(out, in, scratch, size, elem_size);
}
#else
#include "../third_party/kcb/src/bitshuffle.c"
#endif
