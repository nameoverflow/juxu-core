#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

static inline float read_f32_le(const uint8_t *b, int32_t off)
{
    float v;
    memcpy(&v, b + off, sizeof(float));
    return v;
}

double juxu_quantize_act_i8(const float *x, int32_t len, int8_t *out_q)
{
    float max_abs = 1e-7f;
    for (int32_t i = 0; i < len; i++) {
        float a = fabsf(x[i]);
        if (a > max_abs) max_abs = a;
    }
    float inv = 127.0f / max_abs;
    for (int32_t i = 0; i < len; i++) {
        float q = roundf(x[i] * inv);
        if (q < -127.0f) q = -127.0f;
        else if (q > 127.0f) q = 127.0f;
        out_q[i] = (int8_t)q;
    }
    return (double)(max_abs / 127.0f);
}

void juxu_rms_norm(const float *x, const uint8_t *w_bytes, float *out, int32_t d)
{
    float sum_sq = 0.0f;
    for (int32_t i = 0; i < d; i++) {
        sum_sq += x[i] * x[i];
    }
    float inv_rms = 1.0f / sqrtf(sum_sq / (float)d + 1e-5f);
    for (int32_t i = 0; i < d; i++) {
        float gamma = read_f32_le(w_bytes, i * 4);
        out[i] = x[i] * inv_rms * gamma;
    }
}

#if defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
static inline int32x4_t juxu_sdot(int32x4_t acc, int8x16_t a, int8x16_t b)
{
    return vdotq_s32(acc, a, b);
}
#endif

double juxu_int8_dot_row(
    const uint8_t *row_u8,
    double row_scale,
    const int8_t *x_q,
    double x_scale,
    int32_t cols)
{
    const int8_t *rp = (const int8_t *)row_u8;
    int32_t c = 0;
    int32_t acc = 0;
#if defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
    int32x4_t a0 = vdupq_n_s32(0);
    int32x4_t a1 = vdupq_n_s32(0);
    while (c + 32 <= cols) {
        a0 = juxu_sdot(a0, vld1q_s8(rp + c), vld1q_s8(x_q + c));
        a1 = juxu_sdot(a1, vld1q_s8(rp + c + 16), vld1q_s8(x_q + c + 16));
        c += 32;
    }
    while (c + 16 <= cols) {
        a0 = juxu_sdot(a0, vld1q_s8(rp + c), vld1q_s8(x_q + c));
        c += 16;
    }
    acc = vaddvq_s32(vaddq_s32(a0, a1));
#elif defined(__aarch64__)
    int32x4_t acc_v = vdupq_n_s32(0);
    while (c + 16 <= cols) {
        int8x16_t va = vld1q_s8(rp + c);
        int8x16_t vb = vld1q_s8(x_q + c);
        acc_v = vpadalq_s16(acc_v, vmull_s8(vget_low_s8(va), vget_low_s8(vb)));
        acc_v = vpadalq_s16(acc_v, vmull_s8(vget_high_s8(va), vget_high_s8(vb)));
        c += 16;
    }
    acc = vaddvq_s32(acc_v);
#endif
    while (c < cols) {
        acc += (int32_t)rp[c] * (int32_t)x_q[c];
        c++;
    }
    return (double)((float)acc * (float)row_scale * (float)x_scale);
}

void juxu_int8_matvec(
    const uint8_t *w_u8,
    const uint8_t *scales_bytes,
    const uint8_t *bias_bytes,
    const int8_t *x_q,
    double x_scale_d,
    int32_t rows,
    int32_t cols,
    float *out)
{
    const int8_t *w_ptr = (const int8_t *)w_u8;
    float x_scale = (float)x_scale_d;
    int32_t r = 0;

#if defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
    while (r + 4 <= rows) {
        const int8_t *rp0 = w_ptr + (size_t)r * (size_t)cols;
        const int8_t *rp1 = w_ptr + (size_t)(r + 1) * (size_t)cols;
        const int8_t *rp2 = w_ptr + (size_t)(r + 2) * (size_t)cols;
        const int8_t *rp3 = w_ptr + (size_t)(r + 3) * (size_t)cols;
        int32x4_t a0 = vdupq_n_s32(0);
        int32x4_t a1 = vdupq_n_s32(0);
        int32x4_t a2 = vdupq_n_s32(0);
        int32x4_t a3 = vdupq_n_s32(0);
        int32_t c = 0;
        while (c + 32 <= cols) {
            int8x16_t xb0 = vld1q_s8(x_q + c);
            int8x16_t xb1 = vld1q_s8(x_q + c + 16);
            a0 = juxu_sdot(a0, vld1q_s8(rp0 + c), xb0);
            a1 = juxu_sdot(a1, vld1q_s8(rp1 + c), xb0);
            a2 = juxu_sdot(a2, vld1q_s8(rp2 + c), xb0);
            a3 = juxu_sdot(a3, vld1q_s8(rp3 + c), xb0);
            a0 = juxu_sdot(a0, vld1q_s8(rp0 + c + 16), xb1);
            a1 = juxu_sdot(a1, vld1q_s8(rp1 + c + 16), xb1);
            a2 = juxu_sdot(a2, vld1q_s8(rp2 + c + 16), xb1);
            a3 = juxu_sdot(a3, vld1q_s8(rp3 + c + 16), xb1);
            c += 32;
        }
        while (c + 16 <= cols) {
            int8x16_t xb = vld1q_s8(x_q + c);
            a0 = juxu_sdot(a0, vld1q_s8(rp0 + c), xb);
            a1 = juxu_sdot(a1, vld1q_s8(rp1 + c), xb);
            a2 = juxu_sdot(a2, vld1q_s8(rp2 + c), xb);
            a3 = juxu_sdot(a3, vld1q_s8(rp3 + c), xb);
            c += 16;
        }
        int32_t s0 = vaddvq_s32(a0);
        int32_t s1 = vaddvq_s32(a1);
        int32_t s2 = vaddvq_s32(a2);
        int32_t s3 = vaddvq_s32(a3);
        while (c < cols) {
            int32_t xv = (int32_t)x_q[c];
            s0 += (int32_t)rp0[c] * xv;
            s1 += (int32_t)rp1[c] * xv;
            s2 += (int32_t)rp2[c] * xv;
            s3 += (int32_t)rp3[c] * xv;
            c++;
        }
        int32_t sums[4] = { s0, s1, s2, s3 };
        for (int k = 0; k < 4; k++) {
            int32_t rr = r + k;
            float w_sc = read_f32_le(scales_bytes, rr * 4);
            float b = bias_bytes ? read_f32_le(bias_bytes, rr * 4) : 0.0f;
            out[rr] = (float)sums[k] * w_sc * x_scale + b;
        }
        r += 4;
    }
#endif

    while (r < rows) {
        const int8_t *rp = w_ptr + (size_t)r * (size_t)cols;
        double val = juxu_int8_dot_row((const uint8_t *)rp, (double)read_f32_le(scales_bytes, r * 4), x_q, (double)x_scale, cols);
        float b = bias_bytes ? read_f32_le(bias_bytes, r * 4) : 0.0f;
        out[r] = (float)val + b;
        r++;
    }
}

#if defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
#define DEFINE_MATMUL_BATCH_SDOT(B) \
static void juxu_int8_matmul_b##B( \
    const int8_t *w_ptr, \
    const uint8_t *scales_bytes, \
    const uint8_t *bias_bytes, \
    const int8_t *x_q_batch, \
    const float *x_scales, \
    int32_t rows, \
    int32_t cols, \
    float *out_batch) \
{ \
    const int8_t *xp[B]; \
    float xs[B]; \
    float *op[B]; \
    for (int bi = 0; bi < (B); bi++) { \
        xp[bi] = x_q_batch + (size_t)bi * (size_t)cols; \
        xs[bi] = x_scales[bi]; \
        op[bi] = out_batch + (size_t)bi * (size_t)rows; \
    } \
    int32_t r = 0; \
    while (r + 2 <= rows) { \
        const int8_t *rp0 = w_ptr + (size_t)r * (size_t)cols; \
        const int8_t *rp1 = w_ptr + (size_t)(r + 1) * (size_t)cols; \
        int32x4_t a0[B]; \
        int32x4_t a1[B]; \
        for (int bi = 0; bi < (B); bi++) { \
            a0[bi] = vdupq_n_s32(0); \
            a1[bi] = vdupq_n_s32(0); \
        } \
        int32_t c = 0; \
        while (c + 16 <= cols) { \
            int8x16_t w0 = vld1q_s8(rp0 + c); \
            int8x16_t w1 = vld1q_s8(rp1 + c); \
            for (int bi = 0; bi < (B); bi++) { \
                int8x16_t xb = vld1q_s8(xp[bi] + c); \
                a0[bi] = juxu_sdot(a0[bi], w0, xb); \
                a1[bi] = juxu_sdot(a1[bi], w1, xb); \
            } \
            c += 16; \
        } \
        int32_t s0[B]; \
        int32_t s1[B]; \
        for (int bi = 0; bi < (B); bi++) { \
            s0[bi] = vaddvq_s32(a0[bi]); \
            s1[bi] = vaddvq_s32(a1[bi]); \
        } \
        while (c < cols) { \
            int32_t w0v = (int32_t)rp0[c]; \
            int32_t w1v = (int32_t)rp1[c]; \
            for (int bi = 0; bi < (B); bi++) { \
                int32_t xv = (int32_t)xp[bi][c]; \
                s0[bi] += w0v * xv; \
                s1[bi] += w1v * xv; \
            } \
            c++; \
        } \
        float w_sc0 = read_f32_le(scales_bytes, r * 4); \
        float w_sc1 = read_f32_le(scales_bytes, (r + 1) * 4); \
        float b0 = bias_bytes ? read_f32_le(bias_bytes, r * 4) : 0.0f; \
        float b1 = bias_bytes ? read_f32_le(bias_bytes, (r + 1) * 4) : 0.0f; \
        for (int bi = 0; bi < (B); bi++) { \
            op[bi][r] = (float)s0[bi] * w_sc0 * xs[bi] + b0; \
            op[bi][r + 1] = (float)s1[bi] * w_sc1 * xs[bi] + b1; \
        } \
        r += 2; \
    } \
    while (r < rows) { \
        const int8_t *rp = w_ptr + (size_t)r * (size_t)cols; \
        int32x4_t a0[B]; \
        for (int bi = 0; bi < (B); bi++) a0[bi] = vdupq_n_s32(0); \
        int32_t c = 0; \
        while (c + 16 <= cols) { \
            int8x16_t w0 = vld1q_s8(rp + c); \
            for (int bi = 0; bi < (B); bi++) { \
                a0[bi] = juxu_sdot(a0[bi], w0, vld1q_s8(xp[bi] + c)); \
            } \
            c += 16; \
        } \
        float w_sc = read_f32_le(scales_bytes, r * 4); \
        float b0 = bias_bytes ? read_f32_le(bias_bytes, r * 4) : 0.0f; \
        for (int bi = 0; bi < (B); bi++) { \
            int32_t sum = vaddvq_s32(a0[bi]); \
            for (int32_t cc = c; cc < cols; cc++) { \
                sum += (int32_t)rp[cc] * (int32_t)xp[bi][cc]; \
            } \
            op[bi][r] = (float)sum * w_sc * xs[bi] + b0; \
        } \
        r++; \
    } \
}

DEFINE_MATMUL_BATCH_SDOT(2)
DEFINE_MATMUL_BATCH_SDOT(3)
DEFINE_MATMUL_BATCH_SDOT(4)
DEFINE_MATMUL_BATCH_SDOT(5)
DEFINE_MATMUL_BATCH_SDOT(6)
DEFINE_MATMUL_BATCH_SDOT(7)
DEFINE_MATMUL_BATCH_SDOT(8)
#undef DEFINE_MATMUL_BATCH_SDOT
#endif

void juxu_int8_matmul_batch(
    const uint8_t *w_u8,
    const uint8_t *scales_bytes,
    const uint8_t *bias_bytes,
    const int8_t *x_q_batch,
    const float *x_scales,
    int32_t batch,
    int32_t rows,
    int32_t cols,
    float *out_batch)
{
    if (batch <= 0 || rows <= 0) return;
#if defined(__aarch64__) && defined(__ARM_FEATURE_DOTPROD)
    const int8_t *w_ptr = (const int8_t *)w_u8;
    int32_t b0 = 0;
    while (b0 < batch) {
        int32_t rem = batch - b0;
        int32_t chunk = rem > 8 ? 8 : rem;
        const int8_t *xb = x_q_batch + (size_t)b0 * (size_t)cols;
        const float *xs = x_scales + b0;
        float *ob = out_batch + (size_t)b0 * (size_t)rows;
        switch (chunk) {
        case 1:
            juxu_int8_matvec(w_u8, scales_bytes, bias_bytes, xb, (double)xs[0], rows, cols, ob);
            break;
        case 2:
            juxu_int8_matmul_b2(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        case 3:
            juxu_int8_matmul_b3(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        case 4:
            juxu_int8_matmul_b4(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        case 5:
            juxu_int8_matmul_b5(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        case 6:
            juxu_int8_matmul_b6(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        case 7:
            juxu_int8_matmul_b7(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        default:
            juxu_int8_matmul_b8(w_ptr, scales_bytes, bias_bytes, xb, xs, rows, cols, ob);
            break;
        }
        b0 += chunk;
    }
#else
    for (int32_t bi = 0; bi < batch; bi++) {
        juxu_int8_matvec(
            w_u8, scales_bytes, bias_bytes,
            x_q_batch + (size_t)bi * (size_t)cols,
            (double)x_scales[bi],
            rows, cols,
            out_batch + (size_t)bi * (size_t)rows);
    }
#endif
}

void juxu_wkv7_head_step(
    float *state,
    const float *r_h,
    const float *w_h,
    const float *k_h,
    const float *v_h,
    const float *a_h,
    const float *b_h,
    float *out_h,
    int32_t head_dim)
{
    for (int32_t i = 0; i < head_dim; i++) {
        float *row = state + (size_t)i * (size_t)head_dim;
        float sa = 0.0f;
        for (int32_t j = 0; j < head_dim; j++) {
            sa += row[j] * a_h[j];
        }
        float vi = v_h[i];
        float acc = 0.0f;
        for (int32_t j = 0; j < head_dim; j++) {
            float s = row[j] * w_h[j] + sa * b_h[j] + vi * k_h[j];
            row[j] = s;
            acc += s * r_h[j];
        }
        out_h[i] = acc;
    }
}

void juxu_f32_to_row_i8(const float *src, int8_t *dst_q, uint16_t *dst_sc, int32_t n)
{
    int32_t row_idx = 0;
    for (int32_t off = 0; off + 32 <= n; off += 32, row_idx++) {
        const float *r = src + off;
        int8_t *q = dst_q + off;
#if defined(__aarch64__)
        float32x4_t v0 = vld1q_f32(r + 0);
        float32x4_t v1 = vld1q_f32(r + 4);
        float32x4_t v2 = vld1q_f32(r + 8);
        float32x4_t v3 = vld1q_f32(r + 12);
        float32x4_t v4 = vld1q_f32(r + 16);
        float32x4_t v5 = vld1q_f32(r + 20);
        float32x4_t v6 = vld1q_f32(r + 24);
        float32x4_t v7 = vld1q_f32(r + 28);
        float32x4_t m0 = vmaxq_f32(vmaxq_f32(vabsq_f32(v0), vabsq_f32(v1)), vmaxq_f32(vabsq_f32(v2), vabsq_f32(v3)));
        float32x4_t m1 = vmaxq_f32(vmaxq_f32(vabsq_f32(v4), vabsq_f32(v5)), vmaxq_f32(vabsq_f32(v6), vabsq_f32(v7)));
        float mx = vmaxvq_f32(vmaxq_f32(m0, m1));
        float scale = (mx > 1e-12f) ? (mx / 127.0f) : 0.0f;
        float inv = (scale > 0.0f) ? (1.0f / scale) : 0.0f;
        __fp16 hs = (__fp16)scale;
        memcpy(dst_sc + row_idx, &hs, 2);
        int16x8_t s01 = vcombine_s16(
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v0, inv))),
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v1, inv))));
        int16x8_t s23 = vcombine_s16(
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v2, inv))),
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v3, inv))));
        int16x8_t s45 = vcombine_s16(
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v4, inv))),
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v5, inv))));
        int16x8_t s67 = vcombine_s16(
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v6, inv))),
            vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(v7, inv))));
        vst1q_s8(q + 0, vcombine_s8(vqmovn_s16(s01), vqmovn_s16(s23)));
        vst1q_s8(q + 16, vcombine_s8(vqmovn_s16(s45), vqmovn_s16(s67)));
#else
        float mx = 0.0f;
        for (int i = 0; i < 32; i++) {
            float a = fabsf(r[i]);
            if (a > mx) mx = a;
        }
        float scale = (mx > 1e-12f) ? (mx / 127.0f) : 0.0f;
        float inv = (scale > 0.0f) ? (1.0f / scale) : 0.0f;
        __fp16 hs = (__fp16)scale;
        memcpy(dst_sc + row_idx, &hs, 2);
        for (int i = 0; i < 32; i++) {
            int iv = (int)lrintf(r[i] * inv);
            if (iv > 127) iv = 127;
            if (iv < -127) iv = -127;
            q[i] = (int8_t)iv;
        }
#endif
    }
}

void juxu_row_i8_to_f32(const int8_t *src_q, const uint16_t *src_sc, float *dst, int32_t n)
{
    int32_t row_idx = 0;
    for (int32_t off = 0; off + 32 <= n; off += 32, row_idx++) {
        const int8_t *q = src_q + off;
        float *r = dst + off;
        __fp16 hs;
        memcpy(&hs, src_sc + row_idx, 2);
        float scale = (float)hs;
#if defined(__aarch64__)
        int8x16_t q0 = vld1q_s8(q + 0);
        int8x16_t q1 = vld1q_s8(q + 16);
        int16x8_t w0 = vmovl_s8(vget_low_s8(q0));
        int16x8_t w1 = vmovl_s8(vget_high_s8(q0));
        int16x8_t w2 = vmovl_s8(vget_low_s8(q1));
        int16x8_t w3 = vmovl_s8(vget_high_s8(q1));
        vst1q_f32(r + 0,  vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(w0))),  scale));
        vst1q_f32(r + 4,  vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(w0))), scale));
        vst1q_f32(r + 8,  vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(w1))),  scale));
        vst1q_f32(r + 12, vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(w1))), scale));
        vst1q_f32(r + 16, vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(w2))),  scale));
        vst1q_f32(r + 20, vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(w2))), scale));
        vst1q_f32(r + 24, vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(w3))),  scale));
        vst1q_f32(r + 28, vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(w3))), scale));
#else
        for (int i = 0; i < 32; i++) {
            r[i] = (float)q[i] * scale;
        }
#endif
    }
}

void *juxu_empty_buf(void)
{
    static uint8_t s_empty_buf[1] = {0};
    return (void *)s_empty_buf;
}

int32_t juxu_fmt_f64(double v, int32_t decimals, char *buf, int32_t cap)
{
    if (!buf || cap <= 0) return 0;
    if (decimals == 2) return snprintf(buf, (size_t)cap, "%.2f", v);
    if (decimals == 3) return snprintf(buf, (size_t)cap, "%.3f", v);
    return snprintf(buf, (size_t)cap, "%g", v);
}
