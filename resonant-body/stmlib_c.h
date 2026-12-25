// SPDX-License-Identifier: MIT
// C port of the small subset of stmlib used by Elements (MIT, Emilie Gillet).
#ifndef STMLIB_C_H_
#define STMLIB_C_H_

#include <stdint.h>
#include <stddef.h>
#include "resources.h"

#define ST_PI_F 3.14159265358979323846f

#define MAKE_INTEGRAL_FRACTIONAL(x) \
  int32_t x##_integral = (int32_t)(x); \
  float x##_fractional = (x) - (float)(x##_integral);

static inline float st_absf(float x) { return x < 0.0f ? -x : x; }
static inline float st_minf(float a, float b) { return a < b ? a : b; }
static inline float st_maxf(float a, float b) { return a > b ? a : b; }
static inline int st_mini(int a, int b) { return a < b ? a : b; }

static inline float st_interp(const float* table, float index, float size) {
  index *= size;
  int32_t integral = (int32_t)index;
  float fractional = index - (float)integral;
  if (fractional == 0.0f) return table[integral];
  float a = table[integral];
  float b = table[integral + 1];
  return a + (b - a) * fractional;
}

static inline float st_crossfade(float a, float b, float fade) {
  return a + (b - a) * fade;
}

static inline float st_soft_limit(float x) {
  return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

static inline int32_t st_clip16(int32_t x) {
  if (x < -32768) return -32768;
  if (x > 32767) return 32767;
  return x;
}

static inline float st_semitones_to_ratio(float semitones) {
  float pitch = semitones + 128.0f;
  int32_t integral = (int32_t)pitch;
  if (integral < 0) { integral = 0; pitch = 0.0f; }
  if (integral > 255) { integral = 255; pitch = 255.0f; }
  float fractional = pitch - (float)integral;
  if (fractional < 0.0f) fractional = 0.0f;
  if (fractional > 0.9999f) fractional = 0.9999f;
  return lut_pitch_ratio_high[integral] *
      lut_pitch_ratio_low[(int32_t)(fractional * 256.0f)];
}

/* ---- random (stmlib LCG) ---- */
static uint32_t st_rng_state = 0x21u;
static inline void st_rng_seed(uint32_t s) { st_rng_state = s ? s : 0x21u; }
static inline uint32_t st_rng_word(void) {
  st_rng_state = st_rng_state * 1664525u + 1013904223u;
  return st_rng_state;
}
static inline float st_rng_float(void) {
  return (float)st_rng_word() / 4294967296.0f;
}

/* ---- filters ---- */
enum { FILTER_MODE_LOW_PASS = 0, FILTER_MODE_BAND_PASS = 1,
       FILTER_MODE_BAND_PASS_NORMALIZED = 2, FILTER_MODE_HIGH_PASS = 3 };
enum { FREQ_EXACT = 0, FREQ_ACCURATE = 1, FREQ_FAST = 2, FREQ_DIRTY = 3 };

static inline float st_tan_approx(int approx, float f) {
  if (approx == FREQ_DIRTY) {
    const float a = 3.736e-01f * ST_PI_F * ST_PI_F * ST_PI_F;
    return f * (ST_PI_F + a * f * f);
  } else if (approx == FREQ_FAST) {
    const float a = 3.260e-01f * ST_PI_F * ST_PI_F * ST_PI_F;
    const float b = 1.823e-01f * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F;
    float f2 = f * f;
    return f * (ST_PI_F + f2 * (a + b * f2));
  } else if (approx == FREQ_ACCURATE) {
    const float a = 3.333314036e-01f * ST_PI_F * ST_PI_F * ST_PI_F;
    const float b = 1.333923995e-01f * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F;
    const float c = 5.33740603e-02f * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F;
    const float d = 2.900525e-03f * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F;
    const float e = 9.5168091e-03f * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F * ST_PI_F;
    float f2 = f * f;
    return f * (ST_PI_F + f2 * (a + f2 * (b + f2 * (c + f2 * (d + f2 * e)))));
  }
  return f; /* EXACT unused here */
}

typedef struct { float g, r, h, s1, s2; } st_svf;

static inline void st_svf_init(st_svf* s) {
  s->g = st_tan_approx(FREQ_DIRTY, 0.01f);
  s->r = 1.0f / 100.0f;
  s->h = 1.0f / (1.0f + s->r * s->g + s->g * s->g);
  s->s1 = s->s2 = 0.0f;
}
static inline void st_svf_reset(st_svf* s) { s->s1 = s->s2 = 0.0f; }
static inline void st_svf_set_g_r_h(st_svf* s, float g, float r, float h) {
  s->g = g; s->r = r; s->h = h;
}
static inline void st_svf_set_g_r(st_svf* s, float g, float r) {
  s->g = g; s->r = r; s->h = 1.0f / (1.0f + r * g + g * g);
}
static inline void st_svf_set_g_q(st_svf* s, float g, float resonance) {
  s->g = g; s->r = 1.0f / resonance; s->h = 1.0f / (1.0f + s->r * g + g * g);
}
static inline void st_svf_set_f_q(st_svf* s, float f, float resonance, int approx) {
  s->g = st_tan_approx(approx, f);
  s->r = 1.0f / resonance;
  s->h = 1.0f / (1.0f + s->r * s->g + s->g * s->g);
}
static inline float st_svf_tick(st_svf* s, int mode, float in) {
  float hp = (in - s->r * s->s1 - s->g * s->s1 - s->s2) * s->h;
  float bp = s->g * hp + s->s1;
  s->s1 = s->g * hp + bp;
  float lp = s->g * bp + s->s2;
  s->s2 = s->g * bp + lp;
  if (mode == FILTER_MODE_LOW_PASS) return lp;
  if (mode == FILTER_MODE_BAND_PASS) return bp;
  if (mode == FILTER_MODE_BAND_PASS_NORMALIZED) return bp * s->r;
  return hp;
}
static inline void st_svf_process(st_svf* s, int mode, const float* in, float* out, int n) {
  for (int i = 0; i < n; ++i) out[i] = st_svf_tick(s, mode, in[i]);
}

typedef struct { float pole, x, y; } st_dc;
static inline void st_dc_init(st_dc* d, float pole) { d->pole = pole; d->x = 0.0f; d->y = 0.0f; }
static inline void st_dc_process(st_dc* d, float* io, int n) {
  float x = d->x, y = d->y;
  while (n--) {
    float old_x = x;
    x = *io;
    y = y * d->pole + x - old_x;
    *io++ = y;
  }
  d->x = x; d->y = y;
}
static inline float st_dc_tick(st_dc* d, float in) {
  float old_x = d->x;
  d->x = in;
  d->y = d->y * d->pole + in - old_x;
  return d->y;
}

/* ---- delay line (power-of-two length) ---- */
typedef struct {
  float* line;
  size_t max, mask, write_ptr, delay;
} st_dl;

static inline void st_dl_init(st_dl* d, float* line, size_t max) {
  d->line = line;
  d->max = max;
  d->mask = max - 1;
  d->write_ptr = 0;
  d->delay = 1;
  for (size_t i = 0; i < max; ++i) line[i] = 0.0f;
}
static inline void st_dl_set_delay(st_dl* d, size_t delay) { d->delay = delay; }
static inline void st_dl_write(st_dl* d, float sample) {
  d->line[d->write_ptr] = sample;
  d->write_ptr = (d->write_ptr - 1) & d->mask;
}
static inline float st_dl_allpass(st_dl* d, float sample, size_t delay, float coefficient) {
  float read = d->line[(d->write_ptr + delay) & d->mask];
  float write = sample + coefficient * read;
  st_dl_write(d, write);
  return -write * coefficient + read;
}
static inline float st_dl_read_delay(st_dl* d, size_t delay) {
  return d->line[(d->write_ptr + delay) & d->mask];
}
static inline float st_dl_read(st_dl* d) {
  return d->line[(d->write_ptr + d->delay) & d->mask];
}
static inline float st_dl_read_float(st_dl* d, float delay) {
  int32_t integral = (int32_t)delay;
  float fractional = delay - (float)integral;
  float a = d->line[(d->write_ptr + integral) & d->mask];
  float b = d->line[(d->write_ptr + integral + 1) & d->mask];
  return a + (b - a) * fractional;
}
static inline float st_dl_read_hermite(st_dl* d, float delay) {
  int32_t integral = (int32_t)delay;
  float f = delay - (float)integral;
  int32_t t = (int32_t)((d->write_ptr + integral + d->max) & d->mask);
  float xm1 = d->line[(t - 1) & d->mask];
  float x0 = d->line[t];
  float x1 = d->line[(t + 1) & d->mask];
  float x2 = d->line[(t + 2) & d->mask];
  float c = (x1 - xm1) * 0.5f;
  float v = x0 - x1;
  float w = c + v;
  float a = w + v + (x2 - x0) * 0.5f;
  float b_neg = w + a;
  return (((a * f) - b_neg) * f + c) * f + x0;
}
static inline float st_dl_write_read(st_dl* d, float sample, float delay) {
  st_dl_write(d, sample);
  return st_dl_read_float(d, delay);
}

/* ---- cosine oscillator (approximate mode) ---- */
typedef struct { float y1, y0, iir, initial_amplitude; } st_cos;
static inline void st_cos_init_approx(st_cos* o, float frequency) {
  float sign = 16.0f;
  frequency -= 0.25f;
  if (frequency < 0.0f) {
    frequency = -frequency;
  } else {
    if (frequency > 0.5f) {
      frequency -= 0.5f;
    } else {
      sign = -16.0f;
    }
  }
  o->iir = sign * frequency * (1.0f - 2.0f * frequency);
  o->initial_amplitude = o->iir * 0.25f;
}
static inline void st_cos_start(st_cos* o) {
  o->y1 = o->initial_amplitude;
  o->y0 = 0.5f;
}
static inline float st_cos_value(const st_cos* o) { return o->y1 + 0.5f; }
static inline float st_cos_next(st_cos* o) {
  float temp = o->y0;
  o->y0 = o->iir * o->y0 - o->y1;
  o->y1 = temp;
  return temp + 0.5f;
}

#endif
