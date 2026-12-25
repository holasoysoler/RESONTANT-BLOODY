// SPDX-License-Identifier: MIT
// C port of Mutable Instruments Elements DSP (MIT, Emilie Gillet).
// Hardware UI, calibration and embedded samples removed; procedural exciters only.
#include "elements.h"
#include "stmlib_c.h"

#define kMaxBlockSize 16
#define kMaxModes 64
#define kMaxBowedModes 8
#define kMaxDelayLineSize 1024
#define kNumStrings 5
static const float kSampleRate = 32000.0f;

enum { EXCITER_FLAG_RISING_EDGE = 1, EXCITER_FLAG_FALLING_EDGE = 2, EXCITER_FLAG_GATE = 4 };

/* ------------------------------------------------------------------ exciter */
typedef struct {
  int model;
  float parameter;
  float timbre;
  st_svf lp;
  float damp_state;
  float particle_state;
  float particle_range;
  float damping;
  float signature;
  uint32_t phase;
  uint32_t delay;
  uint32_t plectrum_delay;
} exciter;

static void exciter_set_meta(exciter* e, float meta, int first, int last) {
  int count = last - first + 1;
  if (meta < 0.0f) meta = 0.0f;
  if (meta > 1.0f) meta = 1.0f;
  meta *= (float)count;
  int32_t integral = (int32_t)meta;
  float fractional = meta - (float)integral;
  if (integral >= count) { integral = count - 1; fractional = 1.0f; }
  e->model = first + integral;
  e->parameter = fractional;
  if (e->model > EXCITER_MODEL_NOISE) e->model = EXCITER_MODEL_NOISE;
}

static inline float exciter_random_sample(void) {
  return (float)st_rng_word() / 4294967296.0f;
}

static float exciter_pulse_amplitude(float cutoff) {
  uint32_t idx = (uint32_t)(cutoff * 256.0f);
  if (idx > 256) idx = 256;
  return lut_approx_svf_gain[idx];
}

static void exciter_init(exciter* e) {
  for (size_t i = 0; i < sizeof(*e); ++i) ((uint8_t*)e)[i] = 0;
  e->model = EXCITER_MODEL_MALLET;
  e->parameter = 0.0f;
  e->timbre = 0.99f;
  st_svf_init(&e->lp);
  e->particle_state = 0.5f;
}

static void exciter_process_mallet(exciter* e, uint8_t flags, float* out, size_t size) {
  for (size_t i = 0; i < size; ++i) out[i] = 0.0f;
  if (flags & EXCITER_FLAG_RISING_EDGE) {
    e->damp_state = 0.0f;
    if (size) out[0] = exciter_pulse_amplitude(e->timbre);
  }
  if (!(flags & EXCITER_FLAG_GATE)) {
    e->damp_state = 1.0f - 0.95f * (1.0f - e->damp_state);
  }
  e->damping = e->damp_state * (1.0f - e->parameter);
}

static void exciter_process_plectrum(exciter* e, uint8_t flags, float* out, size_t size) {
  float amplitude = exciter_pulse_amplitude(e->timbre);
  float damp = e->damp_state;
  float impulse = 0.0f;
  if (flags & EXCITER_FLAG_RISING_EDGE) {
    impulse = -amplitude * (0.05f + e->signature * 0.2f);
    e->plectrum_delay = (uint32_t)(4096.0f * e->parameter * e->parameter) + 64;
  }
  while (size--) {
    if (e->plectrum_delay) {
      --e->plectrum_delay;
      if (e->plectrum_delay == 0) impulse = amplitude;
      damp = 1.0f - 0.997f * (1.0f - damp);
    } else {
      damp = 0.9f * damp;
    }
    *out++ = impulse;
    impulse = 0.0f;
  }
  e->damping = damp * 0.5f;
  e->damp_state = damp;
}

static void exciter_process_particles(exciter* e, uint8_t flags, float* out, size_t size) {
  if (flags & EXCITER_FLAG_RISING_EDGE) {
    e->particle_state = exciter_random_sample();
    e->particle_state = 1.0f - 0.6f * e->particle_state * e->particle_state;
    e->delay = 0;
    e->particle_range = 1.0f;
  }
  for (size_t i = 0; i < size; ++i) out[i] = 0.0f;
  if (flags & EXCITER_FLAG_GATE) {
    const uint32_t up_probability = (uint32_t)(0.7f * 4294967296.0f);
    const uint32_t down_probability = (uint32_t)(0.3f * 4294967296.0f);
    const float amplitude = exciter_pulse_amplitude(e->timbre);
    while (size--) {
      if (e->delay == 0) {
        float amount = exciter_random_sample();
        amount = 1.05f + 0.5f * amount * amount;
        if (st_rng_word() > up_probability) {
          e->particle_state *= amount;
          if (e->particle_state >= (e->particle_range + 0.25f)) {
            e->particle_state = e->particle_range + 0.25f;
          }
        } else if (st_rng_word() < down_probability) {
          e->particle_state /= amount;
          if (e->particle_state <= 0.02f) e->particle_state = 0.02f;
        }
        e->delay = (uint32_t)(e->particle_state * 0.15f * kSampleRate);
        float gain = 1.0f - e->particle_range;
        gain *= gain;
        *out = e->particle_state * amplitude * (1.0f - gain);
        float decay_factor = 1.0f - e->parameter;
        e->particle_range *= 1.0f - decay_factor * decay_factor * 0.5f;
      } else {
        --e->delay;
      }
      ++out;
    }
  }
}

static void exciter_process_flow(exciter* e, uint8_t flags, float* out, size_t size) {
  float p2 = e->parameter * e->parameter;
  float scale = p2 * p2;
  float threshold = 0.0001f + scale * 0.125f;
  if (flags & EXCITER_FLAG_RISING_EDGE) e->particle_state = 0.5f;
  while (size--) {
    float sample = exciter_random_sample();
    if (sample < threshold) e->particle_state = -e->particle_state;
    *out++ = e->particle_state + (sample - 0.5f - e->particle_state) * scale;
  }
}

static void exciter_process_noise(exciter* e, uint8_t flags, float* out, size_t size) {
  (void)e; (void)flags;
  while (size--) *out++ = exciter_random_sample() - 0.5f;
}

static void exciter_process(exciter* e, uint8_t flags, float* out, size_t size) {
  e->damping = 0.0f;
  switch (e->model) {
    case EXCITER_MODEL_GRANULAR_SAMPLE_PLAYER: exciter_process_flow(e, flags, out, size); break;
    case EXCITER_MODEL_SAMPLE_PLAYER: exciter_process_mallet(e, flags, out, size); break;
    case EXCITER_MODEL_MALLET: exciter_process_mallet(e, flags, out, size); break;
    case EXCITER_MODEL_PLECTRUM: exciter_process_plectrum(e, flags, out, size); break;
    case EXCITER_MODEL_PARTICLES: exciter_process_particles(e, flags, out, size); break;
    case EXCITER_MODEL_FLOW: exciter_process_flow(e, flags, out, size); break;
    case EXCITER_MODEL_NOISE: exciter_process_noise(e, flags, out, size); break;
    default: exciter_process_mallet(e, flags, out, size); break;
  }
  {
    uint32_t cutoff_index = (uint32_t)(e->timbre * 256.0f);
    if (cutoff_index > 256) cutoff_index = 256;
    if (e->model == EXCITER_MODEL_NOISE) {
      uint32_t resonance_index = (uint32_t)(e->parameter * 256.0f);
      if (resonance_index > 256) resonance_index = 256;
      st_svf_set_g_r(&e->lp, lut_approx_svf_g[cutoff_index],
                     lut_approx_svf_r[resonance_index]);
    } else {
      st_svf_set_g_r_h(&e->lp, lut_approx_svf_g[cutoff_index], 2.0f,
                       lut_approx_svf_h[cutoff_index]);
    }
    st_svf_process(&e->lp, FILTER_MODE_LOW_PASS, out, out, (int)size);
  }
}

/* --------------------------------------------------------------------- tube */
#define kTubeDelaySize 2048
typedef struct {
  int32_t delay_ptr;
  float zero_state;
  float pole_state;
  float delay_line[kTubeDelaySize];
} tube;

static void tube_init(tube* t) {
  t->delay_ptr = 0;
  t->zero_state = 0.0f;
  t->pole_state = 0.0f;
  for (size_t i = 0; i < kTubeDelaySize; ++i) t->delay_line[i] = 0.0f;
}

static void tube_process(tube* t, float frequency, float envelope, float damping,
                         float timbre, float* input_output, float gain, size_t size) {
  float delay = 1.0f / frequency;
  while (delay >= (float)kTubeDelaySize) delay *= 0.5f;
  MAKE_INTEGRAL_FRACTIONAL(delay);
  if (envelope >= 1.0f) envelope = 1.0f;
  damping = 3.6f - damping * 1.8f;
  float lpf_coefficient = frequency * (1.0f + timbre * timbre * 256.0f);
  if (lpf_coefficient >= 0.995f) lpf_coefficient = 0.995f;
  int32_t d = t->delay_ptr;
  while (size--) {
    float breath = *input_output * damping + 0.8f;
    float a = t->delay_line[(d + delay_integral) % (int)kTubeDelaySize];
    float b = t->delay_line[(d + delay_integral + 1) % (int)kTubeDelaySize];
    float in = a + (b - a) * delay_fractional;
    float pressure_delta = -0.95f * (in * envelope + t->zero_state) - breath;
    t->zero_state = in;
    float reed = pressure_delta * -0.2f + 0.8f;
    float out = pressure_delta * reed + breath;
    if (out < -5.0f) out = -5.0f;
    if (out > 5.0f) out = 5.0f;
    t->delay_line[d] = out * 0.5f;
    --d;
    if (d < 0) d = (int32_t)kTubeDelaySize - 1;
    t->pole_state += lpf_coefficient * (out - t->pole_state);
    *input_output++ += gain * envelope * t->pole_state;
  }
  t->delay_ptr = d;
}

/* --------------------------------------------------------- multistage env */
enum { ENV_SHAPE_LINEAR = 0, ENV_SHAPE_EXPONENTIAL = 1, ENV_SHAPE_QUARTIC = 2 };
enum { ENVELOPE_FLAG_RISING_EDGE = 1, ENVELOPE_FLAG_FALLING_EDGE = 2, ENVELOPE_FLAG_GATE = 4 };
#define kMaxNumSegments 6

typedef struct {
  float level[kMaxNumSegments];
  float time[kMaxNumSegments];
  int shape[kMaxNumSegments];
  int16_t segment;
  float start_value;
  float value;
  float phase;
  uint16_t num_segments;
  uint16_t sustain_point;
  uint16_t loop_start;
  uint16_t loop_end;
  int hard_reset;
} multistage_env;

static inline float env_interp8(const float* table, float index) {
  return st_interp(table, index, 256.0f);
}

static void env_set_adsr(multistage_env* e, float attack, float decay, float sustain, float release) {
  e->num_segments = 3;
  e->sustain_point = 2;
  e->level[0] = 0.0f;
  e->level[1] = 1.0f;
  e->level[2] = sustain;
  e->level[3] = 0.0f;
  e->time[0] = attack;
  e->time[1] = decay;
  e->time[2] = release;
  e->shape[0] = ENV_SHAPE_QUARTIC;
  e->shape[1] = ENV_SHAPE_EXPONENTIAL;
  e->shape[2] = ENV_SHAPE_EXPONENTIAL;
  e->loop_start = e->loop_end = 0;
}

static void env_init(multistage_env* e) {
  for (size_t i = 0; i < sizeof(*e); ++i) ((uint8_t*)e)[i] = 0;
  env_set_adsr(e, 0.0f, 0.25f, 0.25f, 0.5f);
  e->segment = (int16_t)e->num_segments;
  e->phase = 0.0f;
  e->start_value = 0.0f;
  e->value = 0.0f;
  e->hard_reset = 0;
}

static inline const float* env_curve(int shape) {
  if (shape == ENV_SHAPE_LINEAR) return lut_env_linear;
  if (shape == ENV_SHAPE_EXPONENTIAL) return lut_env_expo;
  return lut_env_quartic;
}

static float env_process(multistage_env* e, uint8_t flags) {
  if (flags & ENVELOPE_FLAG_RISING_EDGE) {
    e->start_value = (e->segment == (int16_t)e->num_segments || e->hard_reset)
        ? e->level[0] : e->value;
    e->segment = 0;
    e->phase = 0.0f;
  } else if ((flags & ENVELOPE_FLAG_FALLING_EDGE) && e->sustain_point) {
    e->start_value = e->value;
    e->segment = (int16_t)e->sustain_point;
    e->phase = 0.0f;
  } else if (e->phase >= 1.0f) {
    e->start_value = e->level[e->segment + 1];
    ++e->segment;
    e->phase = 0.0f;
    if (e->segment == (int16_t)e->loop_end) e->segment = (int16_t)e->loop_start;
  }

  int done = e->segment == (int16_t)e->num_segments;
  int sustained = e->sustain_point && e->segment == (int16_t)e->sustain_point &&
      (flags & ENVELOPE_FLAG_GATE);

  float phase_increment = 0.0f;
  if (!sustained && !done) {
    phase_increment = env_interp8(lut_env_increments, e->time[e->segment]);
  }
  int shape_index = e->shape[e->segment];
  if (shape_index < 0 || shape_index > 2) shape_index = 0;
  float t = env_interp8(env_curve(shape_index), e->phase);
  e->phase += phase_increment;
  e->value = e->start_value + (e->level[e->segment + 1] - e->start_value) * t;
  return e->value;
}

/* ------------------------------------------------------------------- string */
#define kDelayLineSize 2048

typedef struct {
  float x;
  float x_prev;
  float brightness;
  float brightness_increment;
  float damping;
  float damping_increment;
} damping_filter;

static void df_init(damping_filter* d) {
  d->x = 0.0f; d->x_prev = 0.0f;
  d->brightness = 0.0f; d->brightness_increment = 0.0f;
  d->damping = 0.0f; d->damping_increment = 0.0f;
}
static inline void df_configure(damping_filter* d, float damping, float brightness, size_t size) {
  if (!size) {
    d->damping = damping;
    d->brightness = brightness;
    d->damping_increment = 0.0f;
    d->brightness_increment = 0.0f;
  } else {
    float step = 1.0f / (float)size;
    d->damping_increment = (damping - d->damping) * step;
    d->brightness_increment = (brightness - d->brightness) * step;
  }
}
static inline float df_process(damping_filter* d, float x) {
  float h0 = (1.0f + d->brightness) * 0.5f;
  float h1 = (1.0f - d->brightness) * 0.25f;
  float y = d->damping * (h0 * d->x + h1 * (x + d->x_prev));
  d->x_prev = d->x;
  d->x = x;
  d->brightness += d->brightness_increment;
  d->damping += d->damping_increment;
  return y;
}

typedef struct {
  float frequency;
  float dispersion;
  float brightness;
  float damping;
  float position;
  float delay;
  float clamped_position;
  float previous_dispersion;
  float previous_damping_compensation;
  int enable_dispersion;
  float dispersion_noise;
  float src_phase;
  float out_sample[2];
  float aux_sample[2];
  float curved_bridge;
  st_dl string;
  st_dl stretch;
  float string_line[kDelayLineSize];
  float stretch_line[kDelayLineSize / 2];
  damping_filter fir_damping_filter;
  st_svf iir_damping_filter;
  st_dc dc_blocker;
} string_voice;

static void string_set_frequency(string_voice* s, float frequency) { s->frequency = frequency; }
static inline void string_set_dispersion(string_voice* s, float dispersion) {
  dispersion = dispersion < 0.24f
      ? (dispersion - 0.24f) * 4.166f
      : (dispersion > 0.26f ? (dispersion - 0.26f) * 1.35135f : 0.0f);
  s->dispersion = dispersion;
}
static inline void string_set_brightness(string_voice* s, float b) { s->brightness = b; }
static inline void string_set_damping(string_voice* s, float d) { s->damping = d; }
static inline void string_set_position(string_voice* s, float p) { s->position = p; }

static void string_init(string_voice* s, int enable_dispersion) {
  for (size_t i = 0; i < sizeof(*s); ++i) ((uint8_t*)s)[i] = 0;
  s->enable_dispersion = enable_dispersion;
  st_dl_init(&s->string, s->string_line, kDelayLineSize);
  st_dl_init(&s->stretch, s->stretch_line, kDelayLineSize / 2);
  df_init(&s->fir_damping_filter);
  st_svf_init(&s->iir_damping_filter);
  s->frequency = 220.0f / kSampleRate;
  string_set_dispersion(s, 0.25f);
  s->brightness = 0.5f;
  s->damping = 0.3f;
  s->position = 0.8f;
  s->delay = 1.0f / s->frequency;
  s->clamped_position = 0.0f;
  s->previous_dispersion = 0.0f;
  s->dispersion_noise = 0.0f;
  s->curved_bridge = 0.0f;
  s->previous_damping_compensation = 0.0f;
  s->src_phase = 0.0f;
  s->out_sample[0] = s->out_sample[1] = 0.0f;
  s->aux_sample[0] = s->aux_sample[1] = 0.0f;
  st_dc_init(&s->dc_blocker, 1.0f - 20.0f / kSampleRate);
}

static void string_process_internal(
    string_voice* s, int enable_dispersion,
    const float* in, float* out, float* aux, size_t size) {
  float delay = 1.0f / s->frequency;
  if (delay < 4.0f) delay = 4.0f;
  if (delay > (float)(kDelayLineSize - 4)) delay = (float)(kDelayLineSize - 4);

  float src_ratio = delay * s->frequency;
  if (src_ratio >= 0.9999f) {
    s->src_phase = 1.0f;
    src_ratio = 1.0f;
  }
  float clamped_position = 0.5f - 0.98f * st_absf(s->position - 0.5f);

  float delay_state = s->delay;
  float delay_inc = (delay - delay_state) / (float)size;
  float position_state = s->clamped_position;
  float position_inc = (clamped_position - position_state) / (float)size;
  float dispersion_state = s->previous_dispersion;
  float dispersion_inc = (s->dispersion - dispersion_state) / (float)size;
  float damping_comp_state = s->previous_damping_compensation;

  float lf_damping = s->damping * (2.0f - s->damping);
  float rt60 = 0.07f * st_semitones_to_ratio(lf_damping * 96.0f) * kSampleRate;
  float rt60_base_2_12 = st_maxf(-120.0f * delay / src_ratio / rt60, -127.0f);
  float damping_coefficient = st_semitones_to_ratio(rt60_base_2_12);
  float brightness = s->brightness * s->brightness;
  float noise_filter = st_semitones_to_ratio((s->brightness - 1.0f) * 48.0f);
  float damping_cutoff = st_minf(
      24.0f + s->damping * s->damping * 48.0f + s->brightness * s->brightness * 24.0f,
      84.0f);
  float damping_f = st_minf(s->frequency * st_semitones_to_ratio(damping_cutoff), 0.499f);

  if (s->damping >= 0.95f) {
    float to_infinite = 20.0f * (s->damping - 0.95f);
    damping_coefficient += to_infinite * (1.0f - damping_coefficient);
    brightness += to_infinite * (1.0f - brightness);
    damping_f += to_infinite * (0.4999f - damping_f);
    damping_cutoff += to_infinite * (128.0f - damping_cutoff);
  }

  df_configure(&s->fir_damping_filter, damping_coefficient, brightness, size);
  st_svf_set_f_q(&s->iir_damping_filter, damping_f, 0.5f, FREQ_ACCURATE);
  float damping_comp_target = 1.0f - st_interp(lut_svf_shift, damping_cutoff, 1.0f);
  float damping_comp_inc = (damping_comp_target - damping_comp_state) / (float)size;

  while (size--) {
    s->src_phase += src_ratio;
    if (s->src_phase > 1.0f) {
      s->src_phase -= 1.0f;

      delay_state += delay_inc;
      float delay_now = delay_state;
      position_state += position_inc;
      float comb_delay = delay_now * position_state;
      damping_comp_state += damping_comp_inc;
      delay_now *= damping_comp_state;
      delay_now -= 1.0f;

      float sample = 0.0f;
      if (enable_dispersion) {
        float noise = 2.0f * st_rng_float() - 1.0f;
        noise *= 1.0f / (0.2f + noise_filter);
        s->dispersion_noise += noise_filter * (noise - s->dispersion_noise);
        dispersion_state += dispersion_inc;
        float dispersion = dispersion_state;
        float stretch_point = dispersion <= 0.0f
            ? 0.0f
            : dispersion * (2.0f - dispersion) * 0.475f;
        float noise_amount = dispersion > 0.75f ? 4.0f * (dispersion - 0.75f) : 0.0f;
        float bridge_curving = dispersion < 0.0f ? -dispersion : 0.0f;
        noise_amount = noise_amount * noise_amount * 0.025f;
        float ac_blocking_amount = bridge_curving;
        bridge_curving = bridge_curving * bridge_curving * 0.01f;
        float ap_gain = -0.618f * dispersion / (0.15f + st_absf(dispersion));
        float delay_fm = 1.0f;
        delay_fm += s->dispersion_noise * noise_amount;
        delay_fm -= s->curved_bridge * bridge_curving;
        delay_now *= delay_fm;
        float ap_delay = delay_now * stretch_point;
        float main_delay = delay_now - ap_delay;
        if (ap_delay >= 4.0f && main_delay >= 4.0f) {
          sample = st_dl_read_hermite(&s->string, main_delay);
          sample = st_dl_allpass(&s->stretch, sample, (size_t)ap_delay, ap_gain);
        } else {
          sample = st_dl_read_hermite(&s->string, delay_now);
        }
        float s_ac = sample;
        s_ac = st_dc_tick(&s->dc_blocker, s_ac);
        sample += ac_blocking_amount * (s_ac - sample);
        float value = st_absf(sample) - 0.025f;
        float sign = sample > 0.0f ? 1.0f : -1.5f;
        s->curved_bridge = (st_absf(value) + value) * sign;
      } else {
        sample = st_dl_read_hermite(&s->string, delay_now);
      }

      sample += *in;
      sample = df_process(&s->fir_damping_filter, sample);
      sample = st_svf_tick(&s->iir_damping_filter, FILTER_MODE_LOW_PASS, sample);
      st_dl_write(&s->string, sample);

      s->out_sample[1] = s->out_sample[0];
      s->aux_sample[1] = s->aux_sample[0];
      s->out_sample[0] = sample;
      s->aux_sample[0] = st_dl_read_float(&s->string, comb_delay);
    }
    *out++ += st_crossfade(s->out_sample[1], s->out_sample[0], s->src_phase);
    *aux++ += st_crossfade(s->aux_sample[1], s->aux_sample[0], s->src_phase);
    in++;
  }

  s->delay = delay_state;
  s->clamped_position = position_state;
  s->previous_dispersion = dispersion_state;
  s->previous_damping_compensation = damping_comp_state;
}

static void string_process(string_voice* s, const float* in, float* out, float* aux, size_t size) {
  string_process_internal(s, s->enable_dispersion, in, out, aux, size);
}

/* ---------------------------------------------------------------- resonator */
typedef struct {
  float frequency;
  float geometry;
  float brightness;
  float position;
  float previous_position;
  float damping;
  float modulation_frequency;
  float modulation_offset;
  float lfo_phase;
  float bow_signal;
  size_t resolution;
  st_svf f[kMaxModes];
  st_svf f_bow[kMaxBowedModes];
  st_dl d_bow[kMaxBowedModes];
  float d_bow_lines[kMaxBowedModes][kMaxDelayLineSize];
  size_t clock_divider;
} resonator;

static inline float resonator_bow_table(float x, float velocity) {
  x = 0.13f * velocity - x;
  float bow = x;
  bow *= 6.0f;
  bow = st_absf(bow) + 0.75f;
  bow *= bow;
  bow *= bow;
  bow = 0.25f / bow;
  if (bow < 0.0025f) bow = 0.0025f;
  if (bow > 0.245f) bow = 0.245f;
  return x * bow;
}

static void resonator_init(resonator* r) {
  for (size_t i = 0; i < sizeof(*r); ++i) ((uint8_t*)r)[i] = 0;
  for (size_t i = 0; i < kMaxModes; ++i) st_svf_init(&r->f[i]);
  for (size_t i = 0; i < kMaxBowedModes; ++i) {
    st_svf_init(&r->f_bow[i]);
    st_dl_init(&r->d_bow[i], r->d_bow_lines[i], kMaxDelayLineSize);
  }
  r->frequency = 220.0f / kSampleRate;
  r->geometry = 0.25f;
  r->brightness = 0.5f;
  r->damping = 0.3f;
  r->position = 0.999f;
  r->previous_position = 0.0f;
  r->resolution = kMaxModes;
  r->bow_signal = 0.0f;
  r->lfo_phase = 0.0f;
  r->clock_divider = 0;
}

static size_t resonator_compute_filters(resonator* r) {
  ++r->clock_divider;
  float stiffness = st_interp(lut_stiffness, r->geometry, 256.0f);
  float harmonic = r->frequency;
  float stretch_factor = 1.0f;
  float q = 500.0f * st_interp(lut_4_decades, r->damping * 0.8f, 256.0f);
  float brightness_attenuation = 1.0f - r->geometry;
  brightness_attenuation *= brightness_attenuation;
  brightness_attenuation *= brightness_attenuation;
  brightness_attenuation *= brightness_attenuation;
  float brightness = r->brightness * (1.0f - 0.2f * brightness_attenuation);
  float q_loss = brightness * (2.0f - brightness) * 0.85f + 0.15f;
  float q_loss_damping_rate = r->geometry * (2.0f - r->geometry) * 0.1f;
  size_t num_modes = 0;
  size_t limit = r->resolution < kMaxModes ? r->resolution : kMaxModes;
  for (size_t i = 0; i < limit; ++i) {
    int update = i <= 24 || ((i & 1) == (r->clock_divider & 1));
    float partial_frequency = harmonic * stretch_factor;
    if (partial_frequency >= 0.49f) {
      partial_frequency = 0.49f;
    } else {
      num_modes = i + 1;
    }
    if (update) {
      st_svf_set_f_q(&r->f[i], partial_frequency,
                     1.0f + partial_frequency * q, FREQ_FAST);
      if (i < kMaxBowedModes) {
        size_t period = (size_t)(1.0f / partial_frequency);
        while (period >= kMaxDelayLineSize) period >>= 1;
        st_dl_set_delay(&r->d_bow[i], period);
        st_svf_set_g_q(&r->f_bow[i], r->f[i].g,
                       1.0f + partial_frequency * 1500.0f);
      }
    }
    stretch_factor += stiffness;
    if (stiffness < 0.0f) {
      stiffness *= 0.93f;
    } else {
      stiffness *= 0.98f;
    }
    q_loss += q_loss_damping_rate * (1.0f - q_loss);
    harmonic += r->frequency;
    q *= q_loss;
  }
  return num_modes;
}

static void resonator_process(
    resonator* r,
    const float* bow_strength,
    const float* in,
    float* center,
    float* sides,
    size_t size) {
  size_t num_modes = resonator_compute_filters(r);
  size_t num_banded_wg = kMaxBowedModes < num_modes ? kMaxBowedModes : num_modes;
  if (size == 0) return;
  float position_increment = (r->position - r->previous_position) / (float)size;
  while (size--) {
    r->lfo_phase += r->modulation_frequency;
    if (r->lfo_phase >= 1.0f) r->lfo_phase -= 1.0f;
    r->previous_position += position_increment;
    float lfo = r->lfo_phase > 0.5f ? 1.0f - r->lfo_phase : r->lfo_phase;
    st_cos amplitudes;
    st_cos aux_amplitudes;
    st_cos_init_approx(&amplitudes, r->previous_position);
    st_cos_init_approx(&aux_amplitudes, r->modulation_offset + lfo);
    float input = *in++ * 0.125f;
    float sum_center = 0.0f;
    float sum_side = 0.0f;
    st_cos_start(&amplitudes);
    st_cos_start(&aux_amplitudes);
    for (size_t i = 0; i < num_modes; ++i) {
      float s = st_svf_tick(&r->f[i], FILTER_MODE_BAND_PASS, input);
      sum_center += s * st_cos_next(&amplitudes);
      sum_side += s * st_cos_next(&aux_amplitudes);
    }
    *sides++ = sum_side - sum_center;

    float bow_signal = 0.0f;
    input += r->bow_signal;
    st_cos_start(&amplitudes);
    for (size_t i = 0; i < num_banded_wg; ++i) {
      float s = 0.99f * st_dl_read(&r->d_bow[i]);
      bow_signal += s;
      s = st_svf_tick(&r->f_bow[i], FILTER_MODE_BAND_PASS_NORMALIZED, input + s);
      st_dl_write(&r->d_bow[i], s);
      sum_center += s * st_cos_next(&amplitudes) * 8.0f;
    }
    r->bow_signal = resonator_bow_table(bow_signal, *bow_strength++);
    *center++ = sum_center;
  }
}

/* ------------------------------------------------------------------- effects */
typedef struct {
  int32_t write_ptr;
  size_t size, mask;
  uint16_t* buffer;
  st_cos lfo[2];
} fx16;

typedef struct {
  int32_t write_ptr;
  size_t size, mask;
  float* buffer;
  st_cos lfo[2];
} fx32;

static inline uint16_t compress16(float value) {
  int32_t x = (int32_t)(value * 32768.0f);
  x = st_clip16(x);
  return (uint16_t)(int16_t)x;
}
static inline float decompress16(uint16_t value) {
  return (float)(int16_t)value / 32768.0f;
}

static void fx16_init(fx16* fx, uint16_t* buffer, size_t size) {
  fx->buffer = buffer;
  fx->size = size;
  fx->mask = size - 1;
  fx->write_ptr = 0;
  for (size_t i = 0; i < size; ++i) buffer[i] = 0;
  for (int i = 0; i < 2; ++i) {
    fx->lfo[i].y1 = 0.0f; fx->lfo[i].y0 = 0.5f;
    fx->lfo[i].iir = 0.0f; fx->lfo[i].initial_amplitude = 0.0f;
  }
}
static void fx32_init(fx32* fx, float* buffer, size_t size) {
  fx->buffer = buffer;
  fx->size = size;
  fx->mask = size - 1;
  fx->write_ptr = 0;
  for (size_t i = 0; i < size; ++i) buffer[i] = 0.0f;
  for (int i = 0; i < 2; ++i) {
    fx->lfo[i].y1 = 0.0f; fx->lfo[i].y0 = 0.5f;
    fx->lfo[i].iir = 0.0f; fx->lfo[i].initial_amplitude = 0.0f;
  }
}
static inline void fx16_start(fx16* fx, float* lfo_values) {
  --fx->write_ptr;
  if (fx->write_ptr < 0) fx->write_ptr += (int32_t)fx->size;
  if ((fx->write_ptr & 31) == 0) {
    lfo_values[0] = st_cos_next(&fx->lfo[0]);
    lfo_values[1] = st_cos_next(&fx->lfo[1]);
  } else {
    lfo_values[0] = st_cos_value(&fx->lfo[0]);
    lfo_values[1] = st_cos_value(&fx->lfo[1]);
  }
}

/* diffuser: FxEngine<1024, FORMAT_32_BIT> */
typedef struct {
  fx32 engine;
  float buffer[1024];
} diffuser;

static void diffuser_init(diffuser* d) {
  fx32_init(&d->engine, d->buffer, 1024);
}
static void diffuser_process(diffuser* d, float* in_out, size_t size) {
  const int32_t b_ap1 = 0, l_ap1 = 126;
  const int32_t b_ap2 = 127, l_ap2 = 180;
  const int32_t b_ap3 = 308, l_ap3 = 269;
  const int32_t b_ap4 = 578, l_ap4 = 444;
  const float kap = 0.625f;
  fx32* fx = &d->engine;
  const int32_t mask = (int32_t)fx->mask;
  while (size--) {
    --fx->write_ptr;
    if (fx->write_ptr < 0) fx->write_ptr += (int32_t)fx->size;
    float lfo_dummy[2];
    lfo_dummy[0] = st_cos_value(&fx->lfo[0]);
    lfo_dummy[1] = st_cos_value(&fx->lfo[1]);
    (void)lfo_dummy;
    int32_t wp = fx->write_ptr;
    float acc = 0.0f;
    float prev = 0.0f;
    acc += *in_out;
    {
      float r = fx->buffer[(wp + b_ap1 + l_ap1 - 1) & mask];
      prev = r; acc += r * kap;
      fx->buffer[(wp + b_ap1) & mask] = acc;
      acc *= -kap; acc += prev;
    }
    {
      float r = fx->buffer[(wp + b_ap2 + l_ap2 - 1) & mask];
      prev = r; acc += r * kap;
      fx->buffer[(wp + b_ap2) & mask] = acc;
      acc *= -kap; acc += prev;
    }
    {
      float r = fx->buffer[(wp + b_ap3 + l_ap3 - 1) & mask];
      prev = r; acc += r * kap;
      fx->buffer[(wp + b_ap3) & mask] = acc;
      acc *= -kap; acc += prev;
    }
    {
      float r = fx->buffer[(wp + b_ap4 + l_ap4 - 1) & mask];
      prev = r; acc += r * kap;
      fx->buffer[(wp + b_ap4) & mask] = acc;
      acc *= -kap; acc += prev;
    }
    *in_out = acc;
    ++in_out;
  }
}

/* reverb: FxEngine<32768, FORMAT_16_BIT> */
typedef struct {
  fx16 engine;
  float amount;
  float input_gain;
  float reverb_time;
  float diffusion;
  float lp;
  float lp_decay_1;
  float lp_decay_2;
} reverb;

static void reverb_init(reverb* rv, uint16_t* buffer) {
  fx16_init(&rv->engine, buffer, 32768);
  st_cos_init_approx(&rv->engine.lfo[0], (0.5f / 32000.0f) * 32.0f);
  st_cos_start(&rv->engine.lfo[0]);
  st_cos_init_approx(&rv->engine.lfo[1], (0.3f / 32000.0f) * 32.0f);
  st_cos_start(&rv->engine.lfo[1]);
  rv->lp = 0.7f;
  rv->diffusion = 0.625f;
  rv->amount = 0.0f;
  rv->input_gain = 0.2f;
  rv->reverb_time = 0.35f;
  rv->lp_decay_1 = 0.0f;
  rv->lp_decay_2 = 0.0f;
}

static void reverb_process(reverb* rv, float* left, float* right, size_t size) {
  static const int32_t b_ap1 = 0, l_ap1 = 150;
  static const int32_t b_ap2 = 151, l_ap2 = 214;
  static const int32_t b_ap3 = 366, l_ap3 = 319;
  static const int32_t b_ap4 = 686, l_ap4 = 527;
  static const int32_t b_dap1a = 1214, l_dap1a = 2182;
  static const int32_t b_dap1b = 3397, l_dap1b = 2690;
  static const int32_t b_del1 = 6088, l_del1 = 4501;
  static const int32_t b_dap2a = 10590, l_dap2a = 2525;
  static const int32_t b_dap2b = 13116, l_dap2b = 2197;
  static const int32_t b_del2 = 15314;
  fx16* fx = &rv->engine;
  const int32_t mask = (int32_t)fx->mask;
  const float kap = rv->diffusion;
  const float klp = rv->lp;
  const float krt = rv->reverb_time;
  const float amount = rv->amount;
  const float gain = rv->input_gain;
  float lp_1 = rv->lp_decay_1;
  float lp_2 = rv->lp_decay_2;
  uint16_t* buf = fx->buffer;

  while (size--) {
    --fx->write_ptr;
    if (fx->write_ptr < 0) fx->write_ptr += (int32_t)fx->size;
    float lfo[2];
    if ((fx->write_ptr & 31) == 0) {
      lfo[0] = st_cos_next(&fx->lfo[0]);
      lfo[1] = st_cos_next(&fx->lfo[1]);
    } else {
      lfo[0] = st_cos_value(&fx->lfo[0]);
      lfo[1] = st_cos_value(&fx->lfo[1]);
    }
    int32_t wp = fx->write_ptr;
    float acc = 0.0f;
    float prev = 0.0f;
    float wet;
    float apout;

    /* Interpolate(ap1, 10, LFO_1, 80, 1.0f) */
    {
      float offset = 10.0f + 80.0f * lfo[0];
      int32_t oi = (int32_t)offset;
      float of = offset - (float)oi;
      float a = decompress16(buf[(wp + oi + b_ap1) & mask]);
      float b = decompress16(buf[(wp + oi + b_ap1 + 1) & mask]);
      float x = a + (b - a) * of;
      prev = x;
      acc += x * 1.0f;
    }
    /* Write(ap1, 100, 0.0f) */
    buf[(wp + b_ap1 + 100) & mask] = compress16(acc);
    acc *= 0.0f;

    acc += (*left + *right) * gain;

    /* 4 allpass diffusers */
    {
      float r = decompress16(buf[(wp + b_ap1 + l_ap1 - 1) & mask]);
      prev = r; acc += r * kap;
      buf[(wp + b_ap1) & mask] = compress16(acc);
      acc *= -kap; acc += prev;
    }
    {
      float r = decompress16(buf[(wp + b_ap2 + l_ap2 - 1) & mask]);
      prev = r; acc += r * kap;
      buf[(wp + b_ap2) & mask] = compress16(acc);
      acc *= -kap; acc += prev;
    }
    {
      float r = decompress16(buf[(wp + b_ap3 + l_ap3 - 1) & mask]);
      prev = r; acc += r * kap;
      buf[(wp + b_ap3) & mask] = compress16(acc);
      acc *= -kap; acc += prev;
    }
    {
      float r = decompress16(buf[(wp + b_ap4 + l_ap4 - 1) & mask]);
      prev = r; acc += r * kap;
      buf[(wp + b_ap4) & mask] = compress16(acc);
      acc *= -kap; acc += prev;
    }
    apout = acc;

    /* main loop left */
    acc = apout;
    {
      float offset = 6211.0f + 100.0f * lfo[1];
      int32_t oi = (int32_t)offset;
      float of = offset - (float)oi;
      float a = decompress16(buf[(wp + oi + b_del2) & mask]);
      float b = decompress16(buf[(wp + oi + b_del2 + 1) & mask]);
      float x = a + (b - a) * of;
      prev = x;
      acc += x * krt;
    }
    lp_1 += klp * (acc - lp_1);
    acc = lp_1;
    {
      float r = decompress16(buf[(wp + b_dap1a + l_dap1a - 1) & mask]);
      prev = r; acc += r * (-kap);
      buf[(wp + b_dap1a) & mask] = compress16(acc);
      acc *= kap; acc += prev;
    }
    {
      float r = decompress16(buf[(wp + b_dap1b + l_dap1b - 1) & mask]);
      prev = r; acc += r * kap;
      buf[(wp + b_dap1b) & mask] = compress16(acc);
      acc *= -kap; acc += prev;
    }
    buf[(wp + b_del1) & mask] = compress16(acc);
    acc *= 2.0f;
    wet = acc;
    acc = 0.0f;
    *left += (wet - *left) * amount;

    /* main loop right */
    acc = apout;
    {
      float r = decompress16(buf[(wp + b_del1 + l_del1 - 1) & mask]);
      prev = r;
      acc += r * krt;
    }
    lp_2 += klp * (acc - lp_2);
    acc = lp_2;
    {
      float r = decompress16(buf[(wp + b_dap2a + l_dap2a - 1) & mask]);
      prev = r; acc += r * kap;
      buf[(wp + b_dap2a) & mask] = compress16(acc);
      acc *= -kap; acc += prev;
    }
    {
      float r = decompress16(buf[(wp + b_dap2b + l_dap2b - 1) & mask]);
      prev = r; acc += r * (-kap);
      buf[(wp + b_dap2b) & mask] = compress16(acc);
      acc *= kap; acc += prev;
    }
    buf[(wp + b_del2) & mask] = compress16(acc);
    acc *= 2.0f;
    wet = acc;
    acc = 0.0f;
    *right += (wet - *right) * amount;

    ++left;
    ++right;
  }
  rv->lp_decay_1 = lp_1;
  rv->lp_decay_2 = lp_2;
}

/* -------------------------------------------------------------------- voice */
static const float chords[11][5] = {
    { 0.0f, -12.0f, 0.0f, 0.01f, 12.0f },
    { 0.0f, -12.0f, 3.0f, 7.0f,  10.0f },
    { 0.0f, -12.0f, 3.0f, 7.0f,  12.0f },
    { 0.0f, -12.0f, 3.0f, 7.0f,  14.0f },
    { 0.0f, -12.0f, 3.0f, 7.0f,  17.0f },
    { 0.0f, -12.0f, 7.0f, 12.0f, 19.0f },
    { 0.0f, -12.0f, 4.0f, 7.0f,  17.0f },
    { 0.0f, -12.0f, 4.0f, 7.0f,  14.0f },
    { 0.0f, -12.0f, 4.0f, 7.0f,  12.0f },
    { 0.0f, -12.0f, 4.0f, 7.0f,  11.0f },
    { 0.0f, -12.0f, 5.0f, 7.0f,  12.0f },
};

typedef struct {
  multistage_env envelope;
  tube tube;
  exciter bow;
  exciter blow;
  exciter strike;
  diffuser diffuser;
  resonator resonator;
  string_voice string[kNumStrings];
  st_dc dc_blocker;
  float strength;
  float envelope_value;
  float exciter_level;
  float bow_buffer[kMaxBlockSize];
  float bow_strength_buffer[kMaxBlockSize];
  float blow_buffer[kMaxBlockSize];
  float strike_buffer[kMaxBlockSize];
  int previous_gate;
  int resonator_model;
  float chord_index;
} voice;

static void voice_reset_resonator(voice* v) {
  resonator_init(&v->resonator);
  for (size_t i = 0; i < kNumStrings; ++i) string_init(&v->string[i], 1);
  st_dc_init(&v->dc_blocker, 1.0f - 10.0f / kSampleRate);
  v->resonator.resolution = 52;
}

static void voice_init(voice* v) {
  for (size_t i = 0; i < sizeof(*v); ++i) ((uint8_t*)v)[i] = 0;
  env_init(&v->envelope);
  exciter_init(&v->bow);
  exciter_init(&v->blow);
  exciter_init(&v->strike);
  diffuser_init(&v->diffuser);
  tube_init(&v->tube);
  voice_reset_resonator(v);
  v->bow.model = EXCITER_MODEL_FLOW;
  v->bow.parameter = 0.7f;
  v->bow.timbre = 0.5f;
  v->blow.model = EXCITER_MODEL_NOISE;
  env_set_adsr(&v->envelope, 0.5f, 0.5f, 0.5f, 0.5f);
  v->previous_gate = 0;
  v->strength = 0.0f;
  v->exciter_level = 0.0f;
  v->envelope_value = 0.0f;
  v->chord_index = 0.0f;
  v->resonator_model = RESONATOR_MODEL_MODAL;
}

static inline uint8_t voice_gate_flags(voice* v, int gate_in) {
  uint8_t flags = 0;
  if (gate_in) {
    if (!v->previous_gate) flags |= EXCITER_FLAG_RISING_EDGE;
    flags |= EXCITER_FLAG_GATE;
  } else if (v->previous_gate) {
    flags = EXCITER_FLAG_FALLING_EDGE;
  }
  v->previous_gate = gate_in;
  return flags;
}

static void voice_process(
    voice* v,
    const ElementsPatch* patch,
    float frequency,
    float strength,
    int gate_in,
    const float* blow_in,
    const float* strike_in,
    float* raw,
    float* center,
    float* sides,
    size_t size) {
  uint8_t flags = voice_gate_flags(v, gate_in);

  float envelope_gain = 1.0f;
  if (patch->exciter_envelope_shape < 0.4f) {
    float a = patch->exciter_envelope_shape * 0.75f + 0.15f;
    float dr = a * 1.8f;
    env_set_adsr(&v->envelope, a, dr, 0.0f, dr);
    envelope_gain = 5.0f - patch->exciter_envelope_shape * 10.0f;
  } else if (patch->exciter_envelope_shape < 0.6f) {
    float s = (patch->exciter_envelope_shape - 0.4f) * 5.0f;
    env_set_adsr(&v->envelope, 0.45f, 0.81f, s, 0.81f);
  } else {
    float a = (1.0f - patch->exciter_envelope_shape) * 0.75f + 0.15f;
    float dr = a * 1.8f;
    env_set_adsr(&v->envelope, a, dr, 1.0f, dr);
  }
  float envelope_value = env_process(&v->envelope, flags) * envelope_gain;
  float envelope_increment = (envelope_value - v->envelope_value) / (float)size;

  float brightness_factor = 0.4f + 0.6f * patch->resonator_brightness;
  v->bow.timbre = patch->exciter_bow_timbre * brightness_factor;

  v->blow.parameter = patch->exciter_blow_meta;
  v->blow.timbre = patch->exciter_blow_timbre;
  v->blow.signature = patch->exciter_signature;

  float strike_meta = patch->exciter_strike_meta;
  exciter_set_meta(&v->strike,
      strike_meta <= 0.4f ? strike_meta * 0.625f : strike_meta * 1.25f - 0.25f,
      EXCITER_MODEL_SAMPLE_PLAYER, EXCITER_MODEL_PARTICLES);
  v->strike.timbre = patch->exciter_strike_timbre;
  v->strike.signature = patch->exciter_signature;

  exciter_process(&v->bow, flags, v->bow_buffer, size);

  float blow_level = patch->exciter_blow_level * 1.5f;
  float tube_level = blow_level > 1.0f ? (blow_level - 1.0f) * 2.0f : 0.0f;
  blow_level = blow_level < 1.0f ? blow_level * 0.4f : 0.4f;
  exciter_process(&v->blow, flags, v->blow_buffer, size);
  tube_process(&v->tube, frequency, envelope_value, patch->resonator_damping,
               tube_level, v->blow_buffer, tube_level * 0.5f, size);

  for (size_t i = 0; i < size; ++i) {
    v->blow_buffer[i] = v->blow_buffer[i] * blow_level + blow_in[i];
  }
  diffuser_process(&v->diffuser, v->blow_buffer, size);
  exciter_process(&v->strike, flags, v->strike_buffer, size);

  float strike_level = patch->exciter_strike_level * 1.25f;
  float strike_bleed = strike_level > 1.0f ? (strike_level - 1.0f) * 2.0f : 0.0f;
  strike_level = strike_level < 1.0f ? strike_level : 1.0f;
  strike_level *= 1.5f;

  strength *= 256.0f;
  float strength_increment = (strength - v->strength) / (float)size;

  for (size_t i = 0; i < size; ++i) {
    v->strength += strength_increment;
    v->envelope_value += envelope_increment;
    float input_sample = 0.0f;
    float e = v->envelope_value;
    float strength_lut = v->strength;
    if (strength_lut < 0.0f) strength_lut = 0.0f;
    if (strength_lut > 256.0f) strength_lut = 256.0f;
    MAKE_INTEGRAL_FRACTIONAL(strength_lut);
    float accent = lut_accent_gain_coarse[strength_lut_integral] *
        lut_accent_gain_fine[(int32_t)(256.0f * strength_lut_fractional)];
    v->bow_strength_buffer[i] = e * patch->exciter_bow_level;

    v->strike_buffer[i] *= accent;
    e *= accent;

    input_sample += v->bow_buffer[i] * v->bow_strength_buffer[i] * 0.125f * accent;
    input_sample += v->blow_buffer[i] * e;
    input_sample += v->strike_buffer[i] * strike_level;
    input_sample += strike_in[i];
    raw[i] = input_sample * 0.5f;
  }

  for (size_t i = 0; i < size; ++i) {
    float error = raw[i] * raw[i] - v->exciter_level;
    v->exciter_level += error * (error > 0.0f ? 0.5f : 0.001f);
  }

  float damping = patch->resonator_damping;
  damping -= v->strike.damping * strike_level * 0.125f;
  damping -= (1.0f - v->bow_strength_buffer[0]) *
      patch->exciter_bow_level * 0.0625f;
  if (damping <= 0.0f) damping = 0.0f;

  if (v->resonator_model == RESONATOR_MODEL_MODAL) {
    v->resonator.frequency = frequency;
    v->resonator.geometry = patch->resonator_geometry;
    v->resonator.brightness = patch->resonator_brightness;
    v->resonator.position = patch->resonator_position;
    v->resonator.damping = damping;
    v->resonator.modulation_frequency = patch->resonator_modulation_frequency;
    v->resonator.modulation_offset = patch->resonator_modulation_offset;
    resonator_process(&v->resonator, v->bow_strength_buffer, raw, center, sides, size);
  } else {
    size_t num_notes = v->resonator_model == RESONATOR_MODEL_STRING ? 1 : kNumStrings;
    float normalization = 1.0f / (float)num_notes;
    st_dc_process(&v->dc_blocker, raw, (int)size);
    for (size_t i = 0; i < size; ++i) raw[i] *= normalization;

    float chord = patch->resonator_geometry * 10.0f;
    float hysteresis = chord > v->chord_index ? -0.1f : 0.1f;
    int ci = (int)(chord + hysteresis + 0.5f);
    if (ci < 0) ci = 0;
    if (ci > 10) ci = 10;
    v->chord_index = (float)ci;

    for (size_t i = 0; i < size; ++i) { center[i] = 0.0f; sides[i] = 0.0f; }
    for (size_t i = 0; i < num_notes; ++i) {
      float transpose = chords[ci][i];
      string_set_frequency(&v->string[i], frequency * st_semitones_to_ratio(transpose));
      string_set_brightness(&v->string[i], patch->resonator_brightness);
      string_set_position(&v->string[i], patch->resonator_position);
      string_set_damping(&v->string[i], damping);
      if (num_notes == 1) {
        string_set_dispersion(&v->string[i], patch->resonator_geometry);
      } else {
        float b = patch->resonator_brightness;
        string_set_dispersion(&v->string[i], b < 0.5f ? 0.0f : (b - 0.5f) * -0.4f);
      }
      string_process(&v->string[i], raw, center, sides, size);
    }
    for (size_t i = 0; i < size; ++i) {
      float left = center[i];
      float right = sides[i];
      center[i] = left - right;
      sides[i] = left + right;
    }
  }

  for (size_t i = 0; i < size; ++i) {
    center[i] += strike_bleed * v->strike_buffer[i];
  }
}

/* --------------------------------------------------------------------- part */
typedef struct {
  ElementsPatch patch;
  voice voice[1];
  int panic;
  int bypass;
  int previous_gate;
  float note[1];
  float silence[kMaxBlockSize];
  float raw_buffer[kMaxBlockSize];
  float center_buffer[kMaxBlockSize];
  float sides_buffer[kMaxBlockSize];
  float scaled_exciter_level;
  float scaled_resonator_level;
  float resonator_level;
  reverb reverb;
  uint16_t reverb_buffer[32768];
  int resonator_model;
} part;

static part g_part;

static void part_init(part* p) {
  for (size_t i = 0; i < sizeof(*p); ++i) ((uint8_t*)p)[i] = 0;
  p->patch.exciter_envelope_shape = 1.0f;
  p->patch.exciter_bow_level = 0.0f;
  p->patch.exciter_bow_timbre = 0.5f;
  p->patch.exciter_blow_level = 0.0f;
  p->patch.exciter_blow_meta = 0.5f;
  p->patch.exciter_blow_timbre = 0.5f;
  p->patch.exciter_strike_level = 0.8f;
  p->patch.exciter_strike_meta = 0.5f;
  p->patch.exciter_strike_timbre = 0.5f;
  p->patch.exciter_signature = 0.0f;
  p->patch.resonator_geometry = 0.2f;
  p->patch.resonator_brightness = 0.5f;
  p->patch.resonator_damping = 0.25f;
  p->patch.resonator_position = 0.3f;
  p->patch.resonator_modulation_frequency = 0.5f / kSampleRate;
  p->patch.resonator_modulation_offset = 0.1f;
  p->patch.reverb_diffusion = 0.625f;
  p->patch.reverb_lp = 0.7f;
  p->patch.space = 0.5f;
  p->previous_gate = 0;
  p->note[0] = 69.0f;
  for (size_t i = 0; i < kMaxBlockSize; ++i) p->silence[i] = 0.0f;
  voice_init(&p->voice[0]);
  reverb_init(&p->reverb, p->reverb_buffer);
  p->scaled_exciter_level = 0.0f;
  p->scaled_resonator_level = 0.0f;
  p->resonator_level = 0.0f;
  p->panic = 0;
  p->bypass = 0;
  p->resonator_model = RESONATOR_MODEL_MODAL;
}

static int st_bad_float(float x) {
  union { float f; uint32_t u; } v;
  v.f = x;
  return (v.u & 0x7f800000u) == 0x7f800000u;
}

static void part_process(
    part* p,
    const ElementsPerformanceState* ps,
    const float* blow_in,
    const float* strike_in,
    float* main_out,
    float* aux_out,
    size_t size) {
  if (p->bypass || p->panic) {
    if (p->panic) {
      ElementsPatch saved = p->patch;
      int model = p->resonator_model;
      part_init(p);
      p->patch = saved;
      p->resonator_model = model;
      p->resonator_level = 0.0f;
      p->panic = 0;
      for (size_t i = 0; i < size; ++i) { aux_out[i] = 0.0f; main_out[i] = 0.0f; }
    } else {
      for (size_t i = 0; i < size; ++i) {
        aux_out[i] = blow_in[i];
        main_out[i] = strike_in[i];
      }
    }
    return;
  }

  p->previous_gate = ps->gate;
  p->note[0] = ps->note;
  for (size_t i = 0; i < size; ++i) { main_out[i] = 0.0f; aux_out[i] = 0.0f; }

  float space = p->patch.space >= 1.0f ? 1.0f : p->patch.space;
  float raw_gain = space <= 0.05f ? 1.0f :
      (space <= 0.1f ? 2.0f - space * 20.0f : 0.0f);
  space = space >= 0.1f ? space - 0.1f : 0.0f;
  float spread = space <= 0.7f ? space : 0.7f;
  float reverb_amount = space >= 0.5f ? 1.0f * (space - 0.5f) : 0.0f;
  float reverb_time = 0.35f + 1.2f * reverb_amount;

  float midi_pitch = p->note[0] + ps->modulation;
  int32_t pitch = (int32_t)((midi_pitch + 48.0f) * 256.0f);
  if (pitch < 0) pitch = 0;
  else if (pitch >= 65535) pitch = 65535;
  p->voice[0].resonator_model = p->resonator_model;
  voice_process(&p->voice[0], &p->patch,
      lut_midi_to_f_high[pitch >> 8] * lut_midi_to_f_low[pitch & 0xff],
      ps->strength, ps->gate, blow_in, strike_in,
      p->raw_buffer, p->center_buffer, p->sides_buffer, size);

  for (size_t j = 0; j < size; ++j) {
    float side = p->sides_buffer[j] * spread;
    float r = p->center_buffer[j] - side;
    float l = p->center_buffer[j] + side;
    main_out[j] += r;
    aux_out[j] += l + (p->raw_buffer[j] - l) * raw_gain;
  }

  for (size_t i = 0; i < size; ++i) {
    main_out[i] = st_soft_limit(main_out[i]);
    aux_out[i] = st_soft_limit(aux_out[i]);
  }

  float exciter_level = p->voice[0].exciter_level;
  float resonator_level = p->resonator_level;
  int bad = 0;
  for (size_t i = 0; i < size; ++i) {
    if (st_bad_float(main_out[i]) || st_bad_float(aux_out[i])) bad = 1;
    float error = main_out[i] * main_out[i] - resonator_level;
    resonator_level += error * (error > 0.0f ? 0.05f : 0.0005f);
  }
  p->resonator_level = resonator_level;
  if (st_bad_float(resonator_level) || resonator_level >= 200.0f || bad) {
    p->panic = 1;
    for (size_t i = 0; i < size; ++i) { main_out[i] = 0.0f; aux_out[i] = 0.0f; }
    return;
  }

  exciter_level *= 16.0f;
  p->scaled_exciter_level = exciter_level > 0.1f ? 1.0f : exciter_level;
  resonator_level *= 16.0f;
  p->scaled_resonator_level = resonator_level < 1.0f ? resonator_level : 1.0f;

  p->reverb.amount = reverb_amount;
  p->reverb.diffusion = p->patch.reverb_diffusion;
  int freeze = p->patch.space >= 1.75f;
  if (freeze) {
    p->reverb.reverb_time = 1.0f;
    p->reverb.input_gain = 0.0f;
    p->reverb.lp = 1.0f;
  } else {
    p->reverb.reverb_time = reverb_time;
    p->reverb.input_gain = 0.2f;
    p->reverb.lp = p->patch.reverb_lp;
  }
  reverb_process(&p->reverb, main_out, aux_out, size);
  for (size_t i = 0; i < size; ++i) {
    if (st_bad_float(main_out[i]) || st_bad_float(aux_out[i])) {
      p->panic = 1;
      for (size_t j = 0; j < size; ++j) { main_out[j] = 0.0f; aux_out[j] = 0.0f; }
      return;
    }
  }
}

/* ----------------------------------------------------------------- public API */
void elements_init(void) { part_init(&g_part); }
ElementsPatch* elements_patch(void) { return &g_part.patch; }
void elements_set_resonator_model(int model) { g_part.resonator_model = model; }
int elements_resonator_model(void) { return g_part.resonator_model; }
void elements_panic(void) { g_part.panic = 1; }
void elements_retrigger(void) { g_part.voice[0].previous_gate = 0; }

void elements_seed(uint32_t seed) {
  uint32_t signature = 0xf0cacc1au ^ seed;
  signature = signature * 1664525u + 1013904223u;
  float x;
  x = (float)(signature & 7u) / 8.0f;
  signature >>= 3;
  g_part.patch.resonator_modulation_frequency = (0.4f + 0.8f * x) / kSampleRate;
  x = (float)(signature & 7u) / 8.0f;
  signature >>= 3;
  g_part.patch.resonator_modulation_offset = 0.05f + 0.1f * x;
  x = (float)(signature & 7u) / 8.0f;
  signature >>= 3;
  g_part.patch.reverb_diffusion = 0.55f + 0.15f * x;
  x = (float)(signature & 7u) / 8.0f;
  signature >>= 3;
  g_part.patch.reverb_lp = 0.7f + 0.2f * x;
  x = (float)(signature & 7u) / 8.0f;
  signature >>= 3;
  g_part.patch.exciter_signature = x;
}

void elements_process(
    const ElementsPerformanceState* performance_state,
    const float* blow_in,
    const float* strike_in,
    float* main_out,
    float* aux_out,
    size_t size) {
  part_process(&g_part, performance_state, blow_in, strike_in, main_out, aux_out, size);
}

float elements_exciter_level(void) { return g_part.scaled_exciter_level; }
float elements_resonator_level(void) { return g_part.scaled_resonator_level; }
float elements_raw_resonator_level(void) { return g_part.resonator_level; }
