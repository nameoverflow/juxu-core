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

int32_t juxu_fmt_f64(double v, int32_t decimals, char *buf, int32_t cap)
{
    if (!buf || cap <= 0) return 0;
    if (decimals == 2) return snprintf(buf, (size_t)cap, "%.2f", v);
    if (decimals == 3) return snprintf(buf, (size_t)cap, "%.3f", v);
    return snprintf(buf, (size_t)cap, "%g", v);
}
