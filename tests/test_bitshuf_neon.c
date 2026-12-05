/*
 * Differential tests for bitshuf_neon.h against upstream kcb scalar on AArch64.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
#include "bitshuf_neon.h"
#include "bitshuffle.h"

static uint64_t xorshift64(uint64_t *s) {
    uint64_t x = *s;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    *s = x;
    return x;
}

static void fill_pattern(uint8_t *buf, size_t bytes, size_t elem, int pat) {
    uint64_t rng = 0x123456789abcdef0ULL + (uint64_t)pat * 997 + (uint64_t)elem * 31;
    if (pat == 0) {
        for (size_t i = 0; i < bytes; i++)
            buf[i] = (uint8_t)(xorshift64(&rng) >> 32);
    } else if (pat == 1) {
        for (size_t i = 0; i < bytes; i++)
            buf[i] = (i % elem == 0) ? ((xorshift64(&rng) % 7 == 0) ? (uint8_t)(xorshift64(&rng) & 0xff) : 0) : 0;
    } else if (pat == 2) {
        memset(buf, 0, bytes);
    } else {
        for (size_t i = 0; i < bytes; i++)
            buf[i] = (i % elem == 0) ? (uint8_t)(xorshift64(&rng) & 0x0f) : 0;
        if (bytes >= elem * 17) {
            for (size_t k = 0; k < elem; k++) {
                buf[5 * elem + k] = 0xff;
                buf[bytes - elem + k] = 0xff;
            }
        }
    }
}

int main(void) {
    static const size_t elems[] = {1, 2, 3, 4, 6, 8, 16};
    static const size_t sizes_common[] = {8, 16, 24, 32, 64, 120, 128, 136, 248, 256, 264, 512, 1024, 1032, 2048, 2056, 4096};
    static const size_t byte_blocks[] = {8192, 57344, 65536, 253952, 262144};

    size_t max_bytes = 262144 * 16;
    uint8_t *in = (uint8_t *)malloc(max_bytes);
    uint8_t *ref_enc = (uint8_t *)malloc(max_bytes);
    uint8_t *got_enc = (uint8_t *)malloc(max_bytes);
    uint8_t *got_dec = (uint8_t *)malloc(max_bytes);
    uint8_t *scratch = (uint8_t *)malloc(max_bytes);
    int checks = 0;

    if (!in || !ref_enc || !got_enc || !got_dec || !scratch) {
        fprintf(stderr, "oom\n");
        return 1;
    }

    for (size_t ei = 0; ei < sizeof(elems) / sizeof(elems[0]); ei++) {
        size_t e = elems[ei], test_sizes[32], ns = 0;
        for (size_t i = 0; i < sizeof(sizes_common) / sizeof(sizes_common[0]); i++)
            test_sizes[ns++] = sizes_common[i];
        if (e == 1 || e == 2 || e == 4 || e == 8) {
            for (size_t i = 0; i < sizeof(byte_blocks) / sizeof(byte_blocks[0]); i++)
                test_sizes[ns++] = byte_blocks[i] / e;
        }
        for (size_t si = 0; si < ns; si++) {
            size_t n = test_sizes[si], bytes = n * e;
            for (int pat = 0; pat < 4; pat++) {
                fill_pattern(in, bytes, e, pat);
                memset(ref_enc, 0xA5, bytes);
                memset(got_enc, 0x5A, bytes);
                memset(got_dec, 0xC3, bytes);

                if (bitshuf_encode_block((char *)ref_enc, (const char *)in, (char *)scratch, n, e) != 0 ||
                    bitshuf_encode_block_neon((char *)got_enc, (const char *)in, (char *)scratch, n, e) != 0) {
                    fprintf(stderr, "encode failed e=%zu n=%zu\n", e, n);
                    return 1;
                }
                if (memcmp(ref_enc, got_enc, bytes) != 0) {
                    fprintf(stderr, "ENCODE MISMATCH e=%zu n=%zu pat=%d\n", e, n, pat);
                    return 1;
                }
                if (bitshuf_decode_block_neon((char *)got_dec, (const char *)ref_enc, (char *)scratch, n, e) != 0 ||
                    memcmp(in, got_dec, bytes) != 0) {
                    fprintf(stderr, "DECODE MISMATCH e=%zu n=%zu pat=%d\n", e, n, pat);
                    return 1;
                }
                checks++;
            }
        }
    }

    if (bitshuf_encode_block_neon((char *)got_enc, (const char *)in, (char *)scratch, 7, 2) != -1 ||
        bitshuf_decode_block_neon((char *)got_dec, (const char *)ref_enc, (char *)scratch, 7, 2) != -1 ||
        bitshuf_encode_block_neon((char *)got_enc, (const char *)in, NULL, 16, 2) != -1 ||
        bitshuf_decode_block_neon((char *)got_dec, (const char *)ref_enc, NULL, 16, 2) != -1 ||
        bitshuf_encode_block_neon((char *)got_enc, (const char *)in, NULL, 16, 1) != 0 ||
        bitshuf_decode_block_neon((char *)got_dec, (const char *)got_enc, NULL, 16, 1) != 0) {
        fprintf(stderr, "invalid-arg check failed\n");
        return 1;
    }
    checks += 6;

    free(in);
    free(ref_enc);
    free(got_enc);
    free(got_dec);
    free(scratch);
    printf("bitshuf_neon: %d checks, 0 failures\n", checks);
    return 0;
}
#else
int main(void) {
    printf("test_bitshuf_neon: non-aarch64, skipped\n");
    return 0;
}
#endif
