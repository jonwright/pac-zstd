/*
 * Compact, portable AArch64 NEON bitshuffle (baseline ARMv8.0-A <arm_neon.h>).
 * No inline assembly, no data-dependent branches; works across Apple Silicon
 * and any 64-bit ARM CPU.
 *
 * Drop-in replacement for kcb bitshuf_encode_block() / bitshuf_decode_block():
 *   int bitshuf_encode_block_neon(char *out, const char *in, char *scratch, size_t size, size_t elem_size);
 *   int bitshuf_decode_block_neon(char *out, const char *in, char *scratch, size_t size, size_t elem_size);
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef BITSHUF_NEON_H
#define BITSHUF_NEON_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
#include <arm_neon.h>

static inline uint64_t bshuf_transpose8_u64(uint64_t x) {
    uint64_t t;
    t = (x ^ (x >> 7)) & 0x00aa00aa00aa00aaULL; x ^= t ^ (t << 7);
    t = (x ^ (x >> 14)) & 0x0000cccc0000ccccULL; x ^= t ^ (t << 14);
    t = (x ^ (x >> 28)) & 0x00000000f0f0f0f0ULL; x ^= t ^ (t << 28);
    return x;
}

#define BSHUF_BIT_SWAP(a, b, d, m) do {                     \
    uint8x16_t na_ = vbslq_u8((m), (a), vshlq_n_u8((b), d)); \
    uint8x16_t nb_ = vbslq_u8((m), vshrq_n_u8((a), d), (b)); \
    (a) = na_; (b) = nb_;                                    \
} while (0)

#define BSHUF_BIT_SWAP4(a, b) do { \
    uint8x16_t t_ = (a);           \
    (a) = vsliq_n_u8((a), (b), 4); \
    (b) = vsriq_n_u8((b), t_, 4);  \
} while (0)

/* Lane-wise 8x8 bit transpose on 8x16 bytes (involution: shared by encode & decode). */
static inline void bshuf_transpose_bits_8x8(uint8x16_t v[8]) {
    const uint8x16_t m1 = vdupq_n_u8(0x55), m2 = vdupq_n_u8(0x33);
    BSHUF_BIT_SWAP(v[0], v[1], 1, m1); BSHUF_BIT_SWAP(v[2], v[3], 1, m1);
    BSHUF_BIT_SWAP(v[4], v[5], 1, m1); BSHUF_BIT_SWAP(v[6], v[7], 1, m1);
    BSHUF_BIT_SWAP(v[0], v[2], 2, m2); BSHUF_BIT_SWAP(v[1], v[3], 2, m2);
    BSHUF_BIT_SWAP(v[4], v[6], 2, m2); BSHUF_BIT_SWAP(v[5], v[7], 2, m2);
    BSHUF_BIT_SWAP4(v[0], v[4]);       BSHUF_BIT_SWAP4(v[1], v[5]);
    BSHUF_BIT_SWAP4(v[2], v[6]);       BSHUF_BIT_SWAP4(v[3], v[7]);
}

/* 8x16 byte deinterleave: v[k] lane j = input byte 8*j + k (shared by elem=1 & elem=8). */
static inline void bshuf_deinterleave_8(uint8x16_t v[8]) {
    uint8x16_t a0 = vuzp1q_u8(v[0], v[1]), a1 = vuzp2q_u8(v[0], v[1]);
    uint8x16_t a2 = vuzp1q_u8(v[2], v[3]), a3 = vuzp2q_u8(v[2], v[3]);
    uint8x16_t a4 = vuzp1q_u8(v[4], v[5]), a5 = vuzp2q_u8(v[4], v[5]);
    uint8x16_t a6 = vuzp1q_u8(v[6], v[7]), a7 = vuzp2q_u8(v[6], v[7]);
    uint8x16_t b0 = vuzp1q_u8(a0, a2), b2 = vuzp2q_u8(a0, a2);
    uint8x16_t b1 = vuzp1q_u8(a1, a3), b3 = vuzp2q_u8(a1, a3);
    uint8x16_t b4 = vuzp1q_u8(a4, a6), b6 = vuzp2q_u8(a4, a6);
    uint8x16_t b5 = vuzp1q_u8(a5, a7), b7 = vuzp2q_u8(a5, a7);
    v[0] = vuzp1q_u8(b0, b4); v[4] = vuzp2q_u8(b0, b4);
    v[1] = vuzp1q_u8(b1, b5); v[5] = vuzp2q_u8(b1, b5);
    v[2] = vuzp1q_u8(b2, b6); v[6] = vuzp2q_u8(b2, b6);
    v[3] = vuzp1q_u8(b3, b7); v[7] = vuzp2q_u8(b3, b7);
}

/* Inverse of bshuf_deinterleave_8 (shared by elem=1 & elem=8). */
static inline void bshuf_interleave_8(uint8x16_t v[8]) {
    uint8x16_t a0 = vzip1q_u8(v[0], v[1]), a1 = vzip2q_u8(v[0], v[1]);
    uint8x16_t a2 = vzip1q_u8(v[2], v[3]), a3 = vzip2q_u8(v[2], v[3]);
    uint8x16_t a4 = vzip1q_u8(v[4], v[5]), a5 = vzip2q_u8(v[4], v[5]);
    uint8x16_t a6 = vzip1q_u8(v[6], v[7]), a7 = vzip2q_u8(v[6], v[7]);
    uint32x4_t b0 = vreinterpretq_u32_u16(vzip1q_u16(vreinterpretq_u16_u8(a0), vreinterpretq_u16_u8(a2)));
    uint32x4_t b1 = vreinterpretq_u32_u16(vzip2q_u16(vreinterpretq_u16_u8(a0), vreinterpretq_u16_u8(a2)));
    uint32x4_t b2 = vreinterpretq_u32_u16(vzip1q_u16(vreinterpretq_u16_u8(a4), vreinterpretq_u16_u8(a6)));
    uint32x4_t b3 = vreinterpretq_u32_u16(vzip2q_u16(vreinterpretq_u16_u8(a4), vreinterpretq_u16_u8(a6)));
    uint32x4_t b4 = vreinterpretq_u32_u16(vzip1q_u16(vreinterpretq_u16_u8(a1), vreinterpretq_u16_u8(a3)));
    uint32x4_t b5 = vreinterpretq_u32_u16(vzip2q_u16(vreinterpretq_u16_u8(a1), vreinterpretq_u16_u8(a3)));
    uint32x4_t b6 = vreinterpretq_u32_u16(vzip1q_u16(vreinterpretq_u16_u8(a5), vreinterpretq_u16_u8(a7)));
    uint32x4_t b7 = vreinterpretq_u32_u16(vzip2q_u16(vreinterpretq_u16_u8(a5), vreinterpretq_u16_u8(a7)));
    v[0] = vreinterpretq_u8_u32(vzip1q_u32(b0, b2)); v[1] = vreinterpretq_u8_u32(vzip2q_u32(b0, b2));
    v[2] = vreinterpretq_u8_u32(vzip1q_u32(b1, b3)); v[3] = vreinterpretq_u8_u32(vzip2q_u32(b1, b3));
    v[4] = vreinterpretq_u8_u32(vzip1q_u32(b4, b6)); v[5] = vreinterpretq_u8_u32(vzip2q_u32(b4, b6));
    v[6] = vreinterpretq_u8_u32(vzip1q_u32(b5, b7)); v[7] = vreinterpretq_u8_u32(vzip2q_u32(b5, b7));
}

static inline void bshuf_trans_bit_neon(uint8_t *__restrict__ out, const uint8_t *__restrict__ in, size_t n) {
    const size_t p = n / 8;
    if (n >= 128) {
        size_t i = 0;
        for (;;) {
            uint8x16_t v[8];
            for (size_t k = 0; k < 8; k++) v[k] = vld1q_u8(in + i + 16 * k);
            bshuf_deinterleave_8(v);
            bshuf_transpose_bits_8x8(v);
            for (size_t b = 0; b < 8; b++) vst1q_u8(out + b * p + i / 8, v[b]);
            i += 128;
            if (i + 128 <= n) continue;
            if (i == n) return;
            i = n - 128;
        }
    }
    for (size_t i = 0; i < p; i++) {
        uint64_t a; memcpy(&a, in + i * 8, 8);
        uint64_t x = bshuf_transpose8_u64(a);
        for (size_t b = 0; b < 8; b++) out[b * p + i] = (uint8_t)(x >> (8 * b));
    }
}

static inline void bshuf_untrans_bit_neon(uint8_t *__restrict__ out, const uint8_t *__restrict__ in, size_t n) {
    const size_t p = n / 8;
    if (n >= 128) {
        size_t i = 0;
        for (;;) {
            uint8x16_t v[8];
            for (size_t b = 0; b < 8; b++) v[b] = vld1q_u8(in + b * p + i / 8);
            bshuf_transpose_bits_8x8(v);
            bshuf_interleave_8(v);
            for (size_t k = 0; k < 8; k++) vst1q_u8(out + i + 16 * k, v[k]);
            i += 128;
            if (i + 128 <= n) continue;
            if (i == n) return;
            i = n - 128;
        }
    }
    for (size_t i = 0; i < p; i++) {
        uint64_t a = 0;
        for (size_t b = 0; b < 8; b++) a |= (uint64_t)in[b * p + i] << (8 * b);
        uint64_t x = bshuf_transpose8_u64(a);
        memcpy(out + i * 8, &x, 8);
    }
}

static inline void bshuf_deinterleave_bytes(uint8_t *__restrict__ scr, const uint8_t *__restrict__ in,
                                            size_t n, size_t es) {
    size_t i = 0;
    if (es == 2) {
        for (; i + 64 <= n; i += 64) {
            uint8x16x2_t a = vld2q_u8(in + 2 * i + 0),  b = vld2q_u8(in + 2 * i + 32);
            uint8x16x2_t c = vld2q_u8(in + 2 * i + 64), d = vld2q_u8(in + 2 * i + 96);
            vst1q_u8(scr + i + 0,      a.val[0]); vst1q_u8(scr + i + 16,     b.val[0]);
            vst1q_u8(scr + i + 32,     c.val[0]); vst1q_u8(scr + i + 48,     d.val[0]);
            vst1q_u8(scr + n + i + 0,  a.val[1]); vst1q_u8(scr + n + i + 16, b.val[1]);
            vst1q_u8(scr + n + i + 32, c.val[1]); vst1q_u8(scr + n + i + 48, d.val[1]);
        }
        for (; i + 16 <= n; i += 16) {
            uint8x16x2_t a = vld2q_u8(in + 2 * i);
            vst1q_u8(scr + i, a.val[0]); vst1q_u8(scr + n + i, a.val[1]);
        }
    } else if (es == 4) {
        for (; i + 16 <= n; i += 16) {
            uint8x16x4_t a = vld4q_u8(in + 4 * i);
            for (size_t b = 0; b < 4; b++) vst1q_u8(scr + b * n + i, a.val[b]);
        }
    } else {
        for (; i + 16 <= n; i += 16) {
            uint8x16_t v[8];
            for (size_t k = 0; k < 8; k++) v[k] = vld1q_u8(in + 8 * i + 16 * k);
            bshuf_deinterleave_8(v);
            for (size_t b = 0; b < 8; b++) vst1q_u8(scr + b * n + i, v[b]);
        }
    }
    for (; i < n; i++)
        for (size_t b = 0; b < es; b++) scr[b * n + i] = in[es * i + b];
}

static inline void bshuf_interleave_bytes(uint8_t *__restrict__ out, const uint8_t *__restrict__ scr,
                                          size_t n, size_t es) {
    size_t i = 0;
    if (es == 2) {
        for (; i + 32 <= n; i += 32) {
            uint8x16x2_t a = {{vld1q_u8(scr + i),      vld1q_u8(scr + n + i)}};
            uint8x16x2_t b = {{vld1q_u8(scr + i + 16), vld1q_u8(scr + n + i + 16)}};
            vst2q_u8(out + 2 * i, a);
            vst2q_u8(out + 2 * i + 32, b);
        }
    } else if (es == 4) {
        for (; i + 16 <= n; i += 16) {
            uint8x16x4_t a = {{vld1q_u8(scr + 0 * n + i), vld1q_u8(scr + 1 * n + i),
                               vld1q_u8(scr + 2 * n + i), vld1q_u8(scr + 3 * n + i)}};
            vst4q_u8(out + 4 * i, a);
        }
    } else {
        for (; i + 16 <= n; i += 16) {
            uint8x16_t v[8];
            for (size_t b = 0; b < 8; b++) v[b] = vld1q_u8(scr + b * n + i);
            bshuf_interleave_8(v);
            for (size_t k = 0; k < 8; k++) vst1q_u8(out + 8 * i + 16 * k, v[k]);
        }
    }
    for (; i < n; i++)
        for (size_t b = 0; b < es; b++) out[es * i + b] = scr[b * n + i];
}

static inline int bitshuf_encode_block_neon(char *out_, const char *in_, char *scratch,
                                            size_t size, size_t elem_size) {
    if (size & 7u) return -1;
    uint8_t *out = (uint8_t *)out_;
    const uint8_t *in = (const uint8_t *)in_;

    if (elem_size == 1) { bshuf_trans_bit_neon(out, in, size); return 0; }
    if (!scratch) return -1;

    if (elem_size == 2 || elem_size == 4 || elem_size == 8) {
        uint8_t *scr = (uint8_t *)scratch;
        bshuf_deinterleave_bytes(scr, in, size, elem_size);
        for (size_t b = 0; b < elem_size; b++)
            bshuf_trans_bit_neon(out + b * size, scr + b * size, size);
        return 0;
    }

    for (size_t off = 0; off < size; off += 8)
        for (size_t b = 0; b < elem_size; b++) {
            uint8_t buf[8];
            for (size_t k = 0; k < 8; k++) buf[k] = in[(off + k) * elem_size + b];
            uint64_t a; memcpy(&a, buf, 8);
            uint64_t x = bshuf_transpose8_u64(a);
            for (size_t bit = 0; bit < 8; bit++)
                out[(b * 8 + bit) * (size / 8) + off / 8] = (uint8_t)(x >> (8 * bit));
        }
    return 0;
}

static inline int bitshuf_decode_block_neon(char *out_, const char *in_, char *scratch,
                                            size_t size, size_t elem_size) {
    if (size & 7u) return -1;
    uint8_t *out = (uint8_t *)out_;
    const uint8_t *in = (const uint8_t *)in_;

    if (elem_size == 1) { bshuf_untrans_bit_neon(out, in, size); return 0; }
    if (!scratch) return -1;

    if (elem_size == 2 || elem_size == 4 || elem_size == 8) {
        uint8_t *scr = (uint8_t *)scratch;
        for (size_t b = 0; b < elem_size; b++)
            bshuf_untrans_bit_neon(scr + b * size, in + b * size, size);
        bshuf_interleave_bytes(out, scr, size, elem_size);
        return 0;
    }

    for (size_t off = 0; off < size; off += 8)
        for (size_t b = 0; b < elem_size; b++) {
            uint64_t a = 0;
            for (size_t bit = 0; bit < 8; bit++)
                a |= (uint64_t)in[(b * 8 + bit) * (size / 8) + off / 8] << (8 * bit);
            uint64_t x = bshuf_transpose8_u64(a);
            for (size_t k = 0; k < 8; k++) out[(off + k) * elem_size + b] = (uint8_t)(x >> (8 * k));
        }
    return 0;
}

#undef BSHUF_BIT_SWAP
#undef BSHUF_BIT_SWAP4

#endif /* __aarch64__ */
#endif /* BITSHUF_NEON_H */
