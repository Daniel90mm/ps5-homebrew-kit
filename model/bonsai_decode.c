// Fast unpacking of Bonsai's ternary blocks (128 weights, one fp16 scale) to float32, for the laptop reference.
// The formats are those of PrismML's llama.cpp fork (ggml-common.h). bonsai_gguf.py has the same in numpy.
#include <immintrin.h>
#include <stdint.h>
#include <string.h>

// PQ2_0: fp16 scale, then 32 bytes of 2-bit values, low bits first; weight = (q - 1) * scale. 34 bytes.
void pq2_0(const uint8_t *src, float *dst, long blocks) {
    static float lut[256][4] __attribute__((aligned(16)));
    for (int b = 0; b < 256; b++)
        for (int k = 0; k < 4; k++) lut[b][k] = (float)((b >> 2 * k & 3) - 1);
#pragma omp parallel for schedule(static)
    for (long i = 0; i < blocks; i++) {
        const uint8_t *s = src + 34 * i;
        uint16_t half;
        memcpy(&half, s, 2);
        __m128 d = _mm_set1_ps(_cvtsh_ss(half));
        for (int b = 0; b < 32; b++)
            _mm_storeu_ps(dst + 128 * i + 4 * b, _mm_mul_ps(_mm_load_ps(lut[s[2 + b]]), d));
    }
}

// PTQ1_0: 24 bytes of 5 trits, 2 bytes of 4 trits, fp16 scale. 28 bytes.
void ptq1_0(const uint8_t *src, float *dst, long blocks) {
    static const int pow3[5] = {1, 3, 9, 27, 81};
#pragma omp parallel for schedule(static)
    for (long i = 0; i < blocks; i++) {
        const uint8_t *s = src + 28 * i;
        uint16_t half;
        memcpy(&half, s + 26, 2);
        float d = _cvtsh_ss(half), *y = dst + 128 * i;
        const int first[3] = {0, 16, 24}, count[3] = {16, 8, 2}, trits[3] = {5, 5, 4};
        for (int part = 0; part < 3; part++)
            for (int n = 0; n < trits[part]; n++)
                for (int m = 0; m < count[part]; m++) {
                    uint8_t q = s[first[part] + m] * pow3[n];
                    *y++ = (float)((q * 3 >> 8) - 1) * d;
                }
    }
}
