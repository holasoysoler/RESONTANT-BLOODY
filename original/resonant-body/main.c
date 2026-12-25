// SPDX-License-Identifier: MIT
// RESONANT BODY – VIBE FM firmware layer around the Mutable Instruments Elements DSP port.
// Two flows: the audio flow owns the Elements engine and its state; the control flow owns UI, params and lights.
// UI follows the Elements Eurorack panel layout: Contour/Bow/Blow/Strike + Coarse/Fine/FM on top,
// Play/Flow/Mallet/Geometry/Brightness in the middle, three Timbres + Damping/Position/Space at the bottom.
#include "vibe.h"
#include "vibe_dsp.h"
#include "vibe_gfx.h"
#include "elements.h"

VIBE_PARALLEL_AUDIO

#define STAGE_W 960
#define STAGE_H 540
static uint16_t stage_buf[STAGE_W * STAGE_H];

// Organic palette: deep forest body, bone labels, rose blow/flow, jade strike/mallet, amber resonator, sky space
#define C_BG     0x0C100Fu
#define C_BG2    0x111716u
#define C_INK    0xEDE9DFu
#define C_MUTE   0x8B9A90u
#define C_LINE   0x21322Au
#define C_KNOB   0x171D1Bu
#define C_RIM    0x070A09u
#define C_TICK   0x4A5B51u
#define C_CAP    0xEDE6DAu
#define C_PINK   0xE85D8Au
#define C_TEAL   0x35C9B0u
#define C_AMBER  0xFF9A3Cu
#define C_GOLD   0xFFD27Au
#define C_BLUE   0x69A9E8u
#define C_GLOW   0x1A2C24u

// ---- parameters (ids are permanent; names follow the Elements panel) -------------------------------------------
enum {
  P_ENV_SHAPE, P_BOW_LEVEL, P_BLOW_LEVEL, P_STRIKE_LEVEL,
  P_COARSE, P_FINE, P_FM,
  P_BLOW_META, P_STRIKE_META,
  P_BOW_TIMBRE, P_BLOW_TIMBRE, P_STRIKE_TIMBRE,
  P_GEOMETRY, P_BRIGHTNESS, P_DAMPING, P_POSITION,
  P_SPACE, P_MODEL, P_MOD_RATE, P_MOD_OFFSET, P_REVERB_DIFFUSION, P_REVERB_LP,
  P_VOLUME, P_COUNT
};

static const char *const MODEL_CHOICES[] = { "MODAL", "STRING", "STRINGS" };

static const vibe_param PARAMS[P_COUNT] = {
  { "env_shape",    "Contour",    0.0f,   1.0f,  1.0f,   "",  0, 0 },
  { "bow_level",    "Bow",        0.0f,   1.0f,  0.0f,   "",  0, 0 },
  { "blow_level",   "Blow",       0.0f,   1.0f,  0.0f,   "",  0, 0 },
  { "strike_level", "Strike",     0.0f,   1.0f,  0.8f,   "",  0, 0 },
  { "coarse",       "Coarse",    -24.0f,  24.0f,  0.0f,   "st", 0, 0 },
  { "fine",         "Fine",      -50.0f,  50.0f,  0.0f,   "ct", 0, 0 },
  { "fm",           "FM",         0.0f,   1.0f,  0.0f,   "",  0, 0 },
  { "blow_meta",    "Flow",       0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "strike_meta",  "Mallet",     0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "bow_timbre",   "Bow Timbre", 0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "blow_timbre",  "Blow Timbre",0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "strike_timbre","Strike Timb",0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "geometry",     "Geometry",   0.0f,   1.0f,  0.2f,   "",  0, 0 },
  { "brightness",   "Brightness", 0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "damping",      "Damping",    0.0f,   1.0f,  0.25f,  "",  0, 0 },
  { "position",     "Position",   0.0f,   1.0f,  0.3f,   "",  0, 0 },
  { "space",        "Space",      0.0f,   2.0f,  0.5f,   "",  0, 0 },
  { "model",        "Model",      0.0f,   2.0f,  0.0f,   "",  3, MODEL_CHOICES },
  { "mod_rate",     "Mod Rate",   0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "mod_offset",   "Mod Offset", 0.0f,   1.0f,  0.5f,   "",  0, 0 },
  { "reverb_diffusion", "Rev Diff", 0.0f, 1.0f,  0.625f, "",  0, 0 },
  { "reverb_lp",    "Rev LP",     0.0f,   1.0f,  0.7f,   "",  0, 0 },
  { "volume",       "Volume",     0.0f,   1.0f,  0.8f,   "",  0, 0 },
};

static const char *const GROUPS[P_COUNT] = {
  "EXCITER", "EXCITER", "EXCITER", "EXCITER",
  "RESONATOR", "RESONATOR", "RESONATOR",
  "EXCITER", "EXCITER",
  "EXCITER", "EXCITER", "EXCITER",
  "RESONATOR", "RESONATOR", "RESONATOR", "RESONATOR",
  "SPACE", "RESONATOR", "SPACE", "SPACE", "SPACE", "SPACE",
  "OUTPUT"
};

// panel labels (uppercase, like the Elements panel)
static const char *const PANEL_LABEL[P_COUNT] = {
  "CONTOUR", "BOW", "BLOW", "STRIKE",
  "COARSE", "FINE", "FM",
  "FLOW", "MALLET",
  "BOW TIMBRE", "BLOW TIMBRE", "STRIKE TIMBRE",
  "GEOMETRY", "BRIGHTNESS", "DAMPING", "POSITION",
  "SPACE", "MODEL", "MOD RATE", "MOD OFFSET", "REV DIFF", "REV LP",
  "VOLUME"
};

// VIBE FM device pages: K1-K6 select a section, encoders 1-4 always give the four values shown above F1-F6.
#define PAGE_COUNT 6
static const int PAGES[PAGE_COUNT][4] = {
  { P_GEOMETRY, P_BRIGHTNESS, P_DAMPING, P_POSITION },
  { P_ENV_SHAPE, P_BOW_LEVEL, P_BLOW_LEVEL, P_STRIKE_LEVEL },
  { P_BLOW_META, P_BOW_TIMBRE, P_BLOW_TIMBRE, P_STRIKE_TIMBRE },
  { P_SPACE, P_MOD_RATE, P_MOD_OFFSET, P_REVERB_DIFFUSION },
  { P_COARSE, P_FINE, P_FM, -1 },
  { P_STRIKE_META, P_REVERB_LP, P_VOLUME, P_MODEL },
};
static const char *const PAGE_NAMES[PAGE_COUNT] = { "SOUND", "ENV", "TIMBRE", "SPACE", "TUNE", "MORE" };
static const char *const PAGE_TABS[PAGE_COUNT] = { "1 SOUND", "2 ENV", "3 TIMBRE", "4 SPACE", "5 TUNE", "6 MORE" };

typedef struct { int p, cx, cy, r; } KnobDef;

static const KnobDef STAGE_PANEL[] = {
  { P_ENV_SHAPE, 70, 105, 24 }, { P_BOW_LEVEL, 170, 98, 24 }, { P_BLOW_LEVEL, 275, 98, 24 },
  { P_STRIKE_LEVEL, 375, 104, 24 }, { P_COARSE, 600, 96, 24 }, { P_FINE, 700, 96, 24 },
  { P_FM, 820, 108, 24 },
  { P_BLOW_META, 125, 255, 44 }, { P_STRIKE_META, 245, 330, 44 },
  { P_GEOMETRY, 715, 330, 44 }, { P_BRIGHTNESS, 835, 255, 44 },
  { P_BOW_TIMBRE, 75, 455, 22 }, { P_BLOW_TIMBRE, 165, 455, 22 }, { P_STRIKE_TIMBRE, 255, 455, 22 },
  { P_DAMPING, 650, 455, 22 }, { P_POSITION, 740, 455, 22 }, { P_SPACE, 830, 455, 22 },
};
#define STAGE_PANEL_N ((int)(sizeof STAGE_PANEL / sizeof STAGE_PANEL[0]))
#define STAGE_BADGE_X 760
#define STAGE_BADGE_Y 16
#define STAGE_BADGE_W 168
#define STAGE_BADGE_H 44
#define DEV_PAD_X0 354
#define DEV_PAD_Y0 202
#define DEV_PAD_CW 26
#define DEV_PAD_CH 16
#define DEV_PAD_GAP 2

// ---- control-flow state ----------------------------------------------------------------------------------------
static int page;
static int sel = P_ENV_SHAPE;
static int help;
static float edit_vals[P_COUNT];

static volatile int g_latch;
static int held_notes[128];
static float held_vel[128];
static uint32_t held_time[128], held_seq;
static int last_played = -1;
static int current_note = 60;
static uint8_t pad_on[VIBE_PADS];

static int stage_drag_param = -1;
static int stage_drag_ptr = -1;
static int stage_drag_start_y;
static float stage_drag_start_val;
static uint32_t dev_pad_off[VIBE_PADS];
static uint8_t dev_pad_pending[VIBE_PADS];

static void update_labels(void);
static void select_page(int pg);

static const char *const HELP_ROWS[] = {
  "KEYS / MIDI", "play the resonator",
  "PADS 1-16", "play notes C3-D#4, light while held",
  "ENCODERS 1-4", "the four values shown above F1-F6",
  "ENCODER A / B", "volume / selected knob",
  "K1-K6", "sections: SOUND ENV TIMBRE SPACE TUNE MORE",
  "F1 / F2 / F3", "MODEL cycle / HOLD-Release / STOP",
  "F4 / F5 / F6", "RESET this page / PREV page / NEXT page",
  "TOUCH", "tap tabs, knobs, pads or header (header toggles HOLD)",
  "IN 1 / IN 2", "strike / blow excitation audio",
  "STAGE", "full organic control map, drag any knob",
  "HOME", "this overview",
};
#define HELP_N ((int)(sizeof HELP_ROWS / sizeof HELP_ROWS[0] / 2))

// ---- note queue (control -> audio, single writer / single reader) ----------------------------------------------
#define QN 64
typedef struct { int16_t note; uint8_t down; float vel; } note_msg;
static note_msg q[QN];
static volatile uint32_t qw, qr;

static void queue_note(int note, int down, float vel)
{
  if (note < 0 || note > 127) return;
  uint32_t w = qw;
  VIBE_ACQUIRE();
  uint32_t r = qr;
  if (w - r >= QN) { VIBE_RELEASE(); return; }
  q[w % QN].note = (int16_t)note;
  q[w % QN].down = (uint8_t)(down ? 1 : 0);
  q[w % QN].vel = vel;
  VIBE_RELEASE();
  qw = w + 1;
}

// ---- control-flow note handling (latch, pads, key stack) -------------------------------------------------------
static void play_note(int note, int down, float vel) {
  if (note < 0 || note > 127) return;
  if (down) {
    if (!(vel >= 0.05f)) vel = 0.05f;
    if (vel > 1.0f) vel = 1.0f;
    held_notes[note] = 1;
    held_vel[note] = vel;
    held_time[note] = ++held_seq;
    last_played = note;
    current_note = note;
    queue_note(note, 1, vel);
  } else {
    if (held_notes[note]) held_notes[note] = 0;
    if (g_latch) return;
    if (note == last_played) {
      int best = -1;
      uint32_t bestt = 0;
      for (int i = 0; i < 128; i++) {
        if (held_notes[i] && held_time[i] >= bestt) { bestt = held_time[i]; best = i; }
      }
      queue_note(note, 0, 0.0f);
      if (best >= 0) {
        last_played = best;
        current_note = best;
        queue_note(best, 1, held_vel[best]);
      } else {
        last_played = -1;
      }
    } else {
      queue_note(note, 0, 0.0f);
    }
  }
}

static const uint32_t PAD_COL[4] = { C_PINK, C_TEAL, C_AMBER, C_BLUE };

static void pad_event(int id, int down, float vel) {
  if (id < 0 || id >= VIBE_PADS) return;
  int p = id;
  int note = 48 + p;
  if (down) {
    if (!(vel >= 0.05f)) vel = 0.8f;
    if (vel > 1.0f) vel = 1.0f;
    pad_on[p] = 1;
    vibe_led_pad(p, PAD_COL[p % 4], 0.35f + 0.65f * vel);
  } else {
    pad_on[p] = 0;
    vibe_led_pad(p, PAD_COL[p % 4], 0.0f);
  }
  play_note(note, down, vel);
}

static void toggle_latch(void) {
  g_latch = g_latch ? 0 : 1;
  update_labels();
  if (!g_latch) {
    int best = -1;
    uint32_t bestt = 0;
    for (int i = 0; i < 128; i++) {
      if (held_notes[i] && held_time[i] >= bestt) { bestt = held_time[i]; best = i; }
    }
    if (best >= 0) {
      last_played = best;
      current_note = best;
      queue_note(best, 1, held_vel[best]);
    } else if (last_played >= 0) {
      queue_note(last_played, 0, 0.0f);
      last_played = -1;
    }
  }
}

static void stop_all_notes(void) {
  g_latch = 0;
  update_labels();
  for (int i = 0; i < 128; i++) held_notes[i] = 0;
  for (int i = 0; i < VIBE_PADS; i++) {
    if (pad_on[i]) { pad_on[i] = 0; vibe_led_pad(i, C_PINK, 0.0f); }
  }
  if (last_played >= 0) queue_note(last_played, 0, 0.0f);
  last_played = -1;
  stage_drag_param = -1;
  stage_drag_ptr = -1;
}

// ---- audio-flow state (owned by the audio flow only) -----------------------------------------------------------
#define ENG_BLOCK 16
#define ENGINE_SR 32000.0
#define OUT_Q 64
#define IN_HIST 512

static float SR = 48000.0f;
static float step_out;
static float step_in;

static float out_ql[OUT_Q], out_qr[OUT_Q];
static uint32_t q_head, q_tail, q_count;
static double out_phase;

static float in_hist1[IN_HIST], in_hist2[IN_HIST];
static uint32_t in_w;
static double in_pos, hpos;

static int eng_gate;
static int eng_note_id;
static float eng_note;
static float eng_strength;
static int eng_retrig;
static int eng_last_model;
static float vib_phase;

static volatile float meter_exciter, meter_resonator;
static volatile int vis_gate, vis_note;

static inline float clean(float x)
{
  union { float f; uint32_t u; } v;
  v.f = x;
  if ((v.u & 0x7f800000u) == 0x7f800000u) return 0.0f;
  if ((v.u & 0x7f800000u) == 0u) return 0.0f;
  if (x > 1.0f) return 1.0f;
  if (x < -1.0f) return -1.0f;
  return x;
}

static float hist_read(const float *h, double p)
{
  double rel = p - hpos;
  if (rel > -1.0) rel = -1.0;
  else if (rel < -(double)IN_HIST) rel = -(double)IN_HIST;
  int i0 = (int)rel;
  if ((double)i0 > rel) i0--;
  float frac = (float)(rel - (double)i0);
  int i1 = i0 + 1;
  if (i1 > -1) i1 = -1;
  uint32_t idx0 = (in_w + (uint32_t)i0) & (IN_HIST - 1);
  uint32_t idx1 = (in_w + (uint32_t)i1) & (IN_HIST - 1);
  float a = h[idx0], b = h[idx1];
  return a + (b - a) * frac;
}

static void consume_notes(void)
{
  uint32_t w = qw;
  VIBE_ACQUIRE();
  uint32_t r = qr;
  while (r != w) {
    const note_msg *m = &q[r % QN];
    if (m->down) {
      eng_note_id = (int)m->note;
      eng_note = (float)m->note;
      float s = m->vel;
      if (!(s >= 0.05f)) s = 0.05f;
      if (s > 1.0f) s = 1.0f;
      eng_strength = s;
      eng_gate = 1;
      eng_retrig = 1;
    } else if ((int)m->note == eng_note_id && !g_latch) {
      eng_gate = 0;
    }
    r = r + 1;
  }
  qr = r;
  VIBE_RELEASE();
}

static void apply_patch(void)
{
  ElementsPatch *pt = elements_patch();
  pt->resonator_geometry = vibe_param_get(P_GEOMETRY);
  pt->resonator_brightness = vibe_param_get(P_BRIGHTNESS);
  pt->resonator_damping = vibe_param_get(P_DAMPING);
  pt->resonator_position = vibe_param_get(P_POSITION);
  pt->resonator_modulation_frequency = (0.4f + 0.8f * vibe_param_get(P_MOD_RATE)) / 32000.0f;
  pt->resonator_modulation_offset = 0.05f + 0.1f * vibe_param_get(P_MOD_OFFSET);
  pt->reverb_diffusion = vibe_param_get(P_REVERB_DIFFUSION);
  pt->reverb_lp = vibe_param_get(P_REVERB_LP);
  pt->space = vibe_param_get(P_SPACE);
  pt->exciter_envelope_shape = vibe_param_get(P_ENV_SHAPE);
  pt->exciter_bow_level = vibe_param_get(P_BOW_LEVEL);
  pt->exciter_bow_timbre = vibe_param_get(P_BOW_TIMBRE);
  pt->exciter_blow_level = vibe_param_get(P_BLOW_LEVEL);
  pt->exciter_blow_meta = vibe_param_get(P_BLOW_META);
  pt->exciter_blow_timbre = vibe_param_get(P_BLOW_TIMBRE);
  pt->exciter_strike_level = vibe_param_get(P_STRIKE_LEVEL);
  pt->exciter_strike_meta = vibe_param_get(P_STRIKE_META);
  pt->exciter_strike_timbre = vibe_param_get(P_STRIKE_TIMBRE);
  pt->exciter_signature = 0.0f;
  int model = (int)(vibe_param_get(P_MODEL) + 0.5f);
  if (model < 0) model = 0;
  else if (model > 2) model = 2;
  if (model != eng_last_model) {
    eng_last_model = model;
    if (eng_gate) eng_retrig = 1;
  }
  elements_set_resonator_model(model);
}

static void engine_chunk(void)
{
  consume_notes();
  apply_patch();

  float strike[ENG_BLOCK], blow[ENG_BLOCK];
  for (int i = 0; i < ENG_BLOCK; i++) {
    strike[i] = hist_read(in_hist1, in_pos);
    blow[i] = hist_read(in_hist2, in_pos);
    in_pos += (double)step_in;
  }

  float coarse = vibe_param_get(P_COARSE);
  float fine = vibe_param_get(P_FINE) * 0.01f;
  float fm = vibe_param_get(P_FM);
  if (fm < 0.0f) fm = 0.0f;
  if (fm > 1.0f) fm = 1.0f;
  vib_phase += (float)ENG_BLOCK * 5.2f / 32000.0f;
  if (vib_phase >= 1.0f) vib_phase -= 1.0f;
  float vibrato = fm * 0.5f * vd_sin(vib_phase);

  ElementsPerformanceState ps;
  ps.gate = eng_gate;
  ps.note = eng_note;
  ps.modulation = coarse + fine + vibrato;
  ps.strength = eng_strength;

  float main_o[ENG_BLOCK], aux_o[ENG_BLOCK];
  if (eng_retrig) { elements_retrigger(); eng_retrig = 0; }
  elements_process(&ps, blow, strike, main_o, aux_o, ENG_BLOCK);
  vis_gate = eng_gate;
  vis_note = eng_note_id;

  float vol = vibe_param_get(P_VOLUME);
  if (!(vol >= 0.0f)) vol = 0.0f;
  else if (vol > 1.0f) vol = 1.0f;

  for (int i = 0; i < ENG_BLOCK; i++) {
    out_ql[q_tail] = aux_o[i] * vol;
    out_qr[q_tail] = main_o[i] * vol;
    q_tail = (q_tail + 1) & (OUT_Q - 1);
    q_count++;
  }

  meter_exciter = elements_exciter_level();
  meter_resonator = elements_resonator_level();
}

// ---- init ------------------------------------------------------------------------------------------------------
void vibe_on_init(float sample_rate)
{
  SR = sample_rate > 1000.0f ? sample_rate : 48000.0f;
  step_in = (float)((double)SR / ENGINE_SR);
  step_out = (float)(ENGINE_SR / (double)SR);

  elements_init();
  elements_set_resonator_model(0);

  vibe_notes(VIBE_NOTES);
  vibe_params(PARAMS, P_COUNT);
  vibe_param_groups(GROUPS);
  vibe_request(VIBE_REQ_AUDIO_INPUT);
  vibe_input_link(1);
  vf_mode(VF_ALWAYS);
  vf_clicks(1);
  vibe_stage(stage_buf, STAGE_W, STAGE_H, C_BG, VIBE_STAGE_REPLACES);

  vibe_label(VB_K1, "SOUND");
  vibe_label(VB_K2, "ENV");
  vibe_label(VB_K3, "TIMBRE");
  vibe_label(VB_K4, "SPACE");
  vibe_label(VB_K5, "TUNE");
  vibe_label(VB_K6, "MORE");
  page = 0;
  sel = PAGES[0][0];
  help = 0;
  update_labels();
  for (int i = 0; i < P_COUNT; i++) edit_vals[i] = PARAMS[i].def;

  qw = 0; qr = 0;
  q_head = 0; q_tail = 0; q_count = 0;
  // Output lookahead: 32 zero internal frames keep the input reads behind the host write head.
  for (int i = 0; i < 32; i++) { out_ql[i] = 0.0f; out_qr[i] = 0.0f; }
  q_tail = 32;
  q_count = 32;
  out_phase = 0.0;
  in_w = 0;
  in_pos = 0.0;
  hpos = 0.0;
  for (int i = 0; i < IN_HIST; i++) { in_hist1[i] = 0.0f; in_hist2[i] = 0.0f; }
  eng_gate = 0;
  eng_note_id = -1;
  eng_note = 60.0f;
  eng_strength = 0.8f;
  eng_retrig = 0;
  eng_last_model = -1;
  vib_phase = 0.0f;
  for (int i = 0; i < VIBE_PADS; i++) { dev_pad_pending[i] = 0; dev_pad_off[i] = 0; }
  meter_exciter = 0.0f;
  meter_resonator = 0.0f;
  vis_gate = 0;
  vis_note = -1;
  g_latch = 0;
  held_seq = 0;
  last_played = -1;
  current_note = 60;
  for (int i = 0; i < 128; i++) { held_notes[i] = 0; held_vel[i] = 0.8f; held_time[i] = 0; }
  for (int i = 0; i < VIBE_PADS; i++) pad_on[i] = 0;
  stage_drag_param = -1;
  stage_drag_ptr = -1;
}

// ---- parameter + selection helpers -----------------------------------------------------------------------------
static void set_param_value(int p, float v)
{
  if (p < 0 || p >= P_COUNT) return;
  const vibe_param *d = &PARAMS[p];
  if (!(v >= d->min)) v = d->min;
  if (v > d->max) v = d->max;
  if (d->steps > 0) {
    float s = (d->max - d->min) / (float)(d->steps > 1 ? d->steps - 1 : 1);
    int q = (int)((v - d->min) / s + 0.5f);
    v = d->min + (float)q * s;
    if (v > d->max) v = d->max;
  }
  vibe_param_set(p, v);
}

static void adjust_param(int p, float delta)
{
  if (p < 0 || p >= P_COUNT) return;
  const vibe_param *d = &PARAMS[p];
  float range = d->max - d->min;
  float step = d->steps > 0 ? range / (float)(d->steps > 1 ? d->steps - 1 : 1) : range / 100.0f;
  set_param_value(p, vibe_param_get(p) + delta * step);
}

static void update_labels(void)
{
  vibe_label(VB_F1, "MODEL");
  vibe_label(VB_F2, g_latch ? "RELEASE" : "HOLD");
  vibe_label(VB_F3, "STOP");
  vibe_label(VB_F4, "RESET");
  vibe_label(VB_F5, "PREV");
  vibe_label(VB_F6, "NEXT");
}

static void select_page(int pg)
{
  if (pg < 0) pg = PAGE_COUNT - 1;
  if (pg >= PAGE_COUNT) pg = 0;
  page = pg;
  sel = PAGES[page][0];
  if (sel < 0) sel = PAGES[page][1];
}

static void reset_page(void)
{
  for (int i = 0; i < 4; i++) {
    int p = PAGES[page][i];
    if (p >= 0) set_param_value(p, PARAMS[p].def);
  }
}

static void select_next_on_page(int dir)
{
  int n = 0;
  for (int i = 0; i < 4; i++) if (PAGES[page][i] >= 0) n++;
  if (n < 1) return;
  int idx = 0;
  for (int i = 0; i < 4; i++) if (PAGES[page][i] == sel) { idx = i; break; }
  for (int k = 0; k < 4; k++) {
    idx += dir;
    while (idx < 0) idx += 4;
    while (idx >= 4) idx -= 4;
    if (PAGES[page][idx] >= 0) { sel = PAGES[page][idx]; return; }
  }
}

static void cycle_model(void)
{
  int m = (int)(vibe_param_get(P_MODEL) + 0.5f);
  m = (m + 1) % 3;
  set_param_value(P_MODEL, (float)m);
}

static uint32_t cap_color(int p)
{
  if (p == P_BLOW_LEVEL || p == P_BLOW_META || p == P_BLOW_TIMBRE) return C_PINK;
  if (p == P_STRIKE_LEVEL || p == P_STRIKE_META || p == P_STRIKE_TIMBRE) return C_TEAL;
  if (p == P_GEOMETRY || p == P_BRIGHTNESS || p == P_DAMPING || p == P_POSITION) return C_AMBER;
  if (p == P_SPACE || p == P_MOD_RATE || p == P_MOD_OFFSET ||
      p == P_REVERB_DIFFUSION || p == P_REVERB_LP) return C_BLUE;
  if (p == P_FM) return C_GOLD;
  return C_CAP;
}

static uint32_t label_color(int p)
{
  if (p == P_BLOW_LEVEL || p == P_BLOW_META || p == P_BLOW_TIMBRE) return C_PINK;
  if (p == P_STRIKE_LEVEL || p == P_STRIKE_META || p == P_STRIKE_TIMBRE) return C_TEAL;
  if (p == P_GEOMETRY || p == P_BRIGHTNESS || p == P_DAMPING || p == P_POSITION) return C_AMBER;
  if (p == P_SPACE || p == P_MOD_RATE || p == P_MOD_OFFSET ||
      p == P_REVERB_DIFFUSION || p == P_REVERB_LP) return C_BLUE;
  if (p == P_FM) return C_GOLD;
  return C_INK;
}

static void note_name(int midi, char* out)
{
  static const char* const N[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  if (midi < 0 || midi > 127) { out[0] = '-'; out[1] = '-'; out[2] = 0; return; }
  const char* s = N[midi % 12];
  int o = midi / 12 - 1;
  int k = 0;
  while (s[k]) { out[k] = s[k]; k++; }
  if (o >= 10) { out[k++] = (char)('0' + o / 10); out[k++] = (char)('0' + o % 10); }
  else out[k++] = (char)('0' + (o < 0 ? 0 : o));
  out[k] = 0;
}

static void param_value_text(int p, char* out)
{
  const vibe_param *d = &PARAMS[p];
  float v = vibe_param_get(p);
  if (d->choices) {
    int c = (int)(v + 0.5f);
    if (c < 0) c = 0;
    else if (c >= d->steps) c = d->steps - 1;
    const char *s = d->choices[c];
    int k = 0; while (s[k]) { out[k] = s[k]; k++; }
    out[k] = 0;
    return;
  }
  vg_ftoa(v, 2, out);
}

// ---- layouts: hit tests + events -------------------------------------------------------------------------------
static int stage_knob_at(int x, int y, const KnobDef** out)
{
  for (int i = 0; i < STAGE_PANEL_N; i++) {
    int dx = x - STAGE_PANEL[i].cx, dy = y - STAGE_PANEL[i].cy;
    int rr = STAGE_PANEL[i].r + 16;
    if (dx * dx + dy * dy <= rr * rr) { if (out) *out = &STAGE_PANEL[i]; return STAGE_PANEL[i].p; }
  }
  return -1;
}

static void stage_event(const vibe_event* e)
{
  int ptr = (int)e->midi[0];
  if (ptr < 0 || ptr >= 10) ptr = 0;
  int x = VIBE_STAGE_X(e), y = VIBE_STAGE_Y(e);

  if (e->id == VIBE_STAGE_WHEEL) {
    adjust_param(sel, e->value);
    return;
  }
  if (e->id == VIBE_STAGE_DOWN) {
    if (x >= STAGE_BADGE_X && x <= STAGE_BADGE_X + STAGE_BADGE_W &&
        y >= STAGE_BADGE_Y && y <= STAGE_BADGE_Y + STAGE_BADGE_H) {
      cycle_model();
      return;
    }
    int pdx = x - 480, pdy = y - 450;
    if (pdx * pdx + pdy * pdy <= 46 * 46) {
      toggle_latch();
      return;
    }
    const KnobDef* k = 0;
    int p = stage_knob_at(x, y, &k);
    if (p >= 0 && k) {
      sel = p;
      stage_drag_param = p;
      stage_drag_ptr = ptr;
      stage_drag_start_y = y;
      stage_drag_start_val = vibe_param_get(p);
    }
  } else if (e->id == VIBE_STAGE_MOVE) {
    if (stage_drag_ptr == ptr && stage_drag_param >= 0) {
      const vibe_param *d = &PARAMS[stage_drag_param];
      float range = d->max - d->min;
      float v = stage_drag_start_val + (float)(stage_drag_start_y - y) * range / 300.0f;
      set_param_value(stage_drag_param, v);
    }
  } else if (e->id == VIBE_STAGE_UP) {
    if (stage_drag_ptr == ptr) {
      stage_drag_param = -1;
      stage_drag_ptr = -1;
    }
  }
}

static void note_event(const vibe_event *e)
{
  float vel = e->value;
  if (!(vel >= 0.05f)) vel = 0.05f;
  play_note((int)e->id, e->down ? 1 : 0, vel);
}

static void service_pad_tap(void)
{
  uint32_t now = (uint32_t)vibe_frames();
  for (int i = 0; i < VIBE_PADS; i++) {
    if (dev_pad_pending[i] && now >= dev_pad_off[i]) {
      dev_pad_pending[i] = 0;
      pad_event(i, 0, 0.0f);
    }
  }
}

// ---- events ----------------------------------------------------------------------------------------------------
void vibe_on_event(const vibe_event *e)
{
  // HELP is modal: controls stay frozen, but note/pad releases still pass so nothing sticks.
  if (help) {
    if (e->type == VIBE_EV_BUTTON && e->down &&
        (e->id == VB_HOME || e->id == VB_RETURN || e->id == VB_MENU)) {
      help = 0;
      vf_enable(1);
      if (e->id == VB_RETURN) select_page(0);
      return;
    }
    if (e->type == VIBE_EV_NOTE) { note_event(e); return; }
    if (e->type == VIBE_EV_PAD) { pad_event((int)e->id, e->down ? 1 : 0, e->value); return; }
    return;
  }

  int id = 0, r = vf_event(e, &id);
  if (r != VF_NO) {
    if (r == VF_CHANGED && id >= 0 && id < P_COUNT) {
      set_param_value(id, edit_vals[id]);
      sel = id;
    } else if (r == VF_PRESS) {
      if (id == 100) toggle_latch();
      else if (id == 101) cycle_model();
    } else if (r == VF_MOVED) {
      int f = vf_focus();
      if (f >= 0 && f < P_COUNT) sel = f;
    }
    return;
  }

  switch (e->type) {
  case VIBE_EV_NOTE:
    note_event(e);
    break;

  case VIBE_EV_PAD:
    pad_event((int)e->id, e->down ? 1 : 0, e->value);
    break;

  case VIBE_EV_STAGE:
    stage_event(e);
    break;

  case VIBE_EV_BUTTON:
    if (!e->down) break;
    switch (e->id) {
    case VB_F1: cycle_model(); break;
    case VB_F2: toggle_latch(); break;
    case VB_F3: stop_all_notes(); break;
    case VB_F4: reset_page(); break;
    case VB_F5: select_page(page - 1); break;
    case VB_F6: select_page(page + 1); break;
    case VB_K1: case VB_K2: case VB_K3: case VB_K4: case VB_K5: case VB_K6:
      select_page(e->id - VB_K1);
      break;
    case VB_MENU: case VB_HOME: help = 1; vf_enable(0); break;
    case VB_RETURN: help = 0; vf_enable(1); select_page(0); break;
    case VB_LEFT: select_page(page - 1); break;
    case VB_RIGHT: select_page(page + 1); break;
    case VB_PLAY: toggle_latch(); break;
    case VB_STOP: stop_all_notes(); break;
    default: break;
    }
    break;

  case VIBE_EV_ENCODER: {
    int p = -1;
    if (e->id <= VE_4) p = PAGES[page][e->id];
    else if (e->id == VE_A) p = P_VOLUME;
    else if (e->id == VE_B) p = sel;
    if (p >= 0) {
      adjust_param(p, e->value);
      if (e->id != VE_A) sel = p;
    }
    break;
  }

  case VIBE_EV_TOUCH:
    if (e->id == VIBE_TOUCH_DOWN) {
      int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e);
      if (y < 32) {
        if (x >= 418 && x <= 478) cycle_model();
        else toggle_latch();
      } else if (y >= DEV_PAD_Y0 && y < DEV_PAD_Y0 + 4 * (DEV_PAD_CH + DEV_PAD_GAP) - DEV_PAD_GAP &&
                 x >= DEV_PAD_X0 && x < DEV_PAD_X0 + 4 * (DEV_PAD_CW + DEV_PAD_GAP) - DEV_PAD_GAP) {
        int col = (x - DEV_PAD_X0) / (DEV_PAD_CW + DEV_PAD_GAP);
        int row = (y - DEV_PAD_Y0) / (DEV_PAD_CH + DEV_PAD_GAP);
        int lx = (x - DEV_PAD_X0) % (DEV_PAD_CW + DEV_PAD_GAP);
        int ly = (y - DEV_PAD_Y0) % (DEV_PAD_CH + DEV_PAD_GAP);
        if (col >= 0 && col < 4 && row >= 0 && row < 4 && lx < DEV_PAD_CW && ly < DEV_PAD_CH) {
          int pad = row * 4 + col;
          pad_event(pad, 1, 0.85f);
          dev_pad_pending[pad] = 1;
          dev_pad_off[pad] = (uint32_t)(vibe_frames() + (uint64_t)(SR * 0.25f));
        }
      }
    }
    break;

  case VIBE_EV_PARAM:
    break;

  default:
    break;
  }
}

// ---- audio -----------------------------------------------------------------------------------------------------
void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames)
{
  if (frames <= 0) return;

  const float *i1 = in ? in : vibe_input(0);
  const float *i2 = vibe_input(1);
  for (int n = 0; n < frames; n++) {
    in_hist1[in_w] = i1 ? i1[n] : 0.0f;
    in_hist2[in_w] = i2 ? i2[n] : 0.0f;
    in_w = (in_w + 1) & (IN_HIST - 1);
  }
  hpos += (double)frames;

  for (int n = 0; n < frames; n++) {
    if (q_count < 2) engine_chunk();
    uint32_t h0 = q_head, h1 = (q_head + 1) & (OUT_Q - 1);
    float l = out_ql[h0] + (out_ql[h1] - out_ql[h0]) * (float)out_phase;
    float r = out_qr[h0] + (out_qr[h1] - out_qr[h0]) * (float)out_phase;
    out_phase += (double)step_out;
    while (out_phase >= 1.0) {
      out_phase -= 1.0;
      q_head = (q_head + 1) & (OUT_Q - 1);
      q_count--;
      if (q_count < 2) engine_chunk();
    }
    out_l[n] = clean(l);
    out_r[n] = clean(r);
  }
}

// ---- drawing ---------------------------------------------------------------------------------------------------
static void arc_ring(float cx, float cy, int r, int seg, float a0, float a1, float w, uint32_t col)
{
  float px = 0.0f, py = 0.0f;
  for (int i = 0; i <= seg; i++) {
    float t = a0 + (a1 - a0) * (float)i / (float)seg;
    float x = cx + vd_sin(t + 0.25f) * (float)r;
    float y = cy + vd_sin(t) * (float)r;
    if (i) vg_line(px, py, x, y, w, col);
    px = x; py = y;
  }
}

static uint32_t rng_draw(uint32_t* s)
{
  *s = (*s) * 1664525u + 1013904223u;
  return (*s) >> 8;
}

static void organic_bg(int w, int h, int seed, int heavy)
{
  vg_clear(C_BG);
  // soft organic colour field
  vg_circle((float)(w * 18 / 100), (float)(h * 30 / 100), (float)(w * 22 / 100), 0x101715u);

  // flowing topographic contours (slow tide while sounding)
  uint32_t f = (vis_gate || meter_exciter > 0.01f || meter_resonator > 0.01f)
      ? (vibe_frames() & 0xfffff) : 0u;
  float drift = (float)f * 0.0000045f;
  int lines = 3;
  int seg = heavy ? 20 : 16;
  for (int k = 0; k < lines; k++) {
    float base = (float)h * (0.16f + 0.15f * (float)k) + (float)(k & 1) * 14.0f;
    float prevx = 0.0f, prevy = 0.0f;
    for (int i = 0; i <= seg; i++) {
      float t = (float)i / (float)seg;
      float x = t * (float)w;
      float y = base
        + vd_sin(t * (1.2f + 0.25f * (float)k) + 0.13f * (float)k + drift + (float)seed * 0.01f) * (float)(h / 14)
        + vd_sin(t * 2.7f + 0.4f * (float)k - drift * 0.7f) * (float)(h / 38);
      if (i) vg_line(prevx, prevy, x, y, 1.0f, (k & 1) ? 0x1E2E26u : 0x1A2822u);
      prevx = x; prevy = y;
    }
  }

  // drifting spores
  uint32_t s = 0x9E3779B9u ^ (uint32_t)(seed * 2654435761u);
  int count = heavy ? 20 : 12;
  for (int i = 0; i < count; i++) {
    float x = (float)(rng_draw(&s) % 1000) / 1000.0f * (float)w;
    float y = (float)(rng_draw(&s) % 1000) / 1000.0f * (float)h;
    int r = 1 + (int)(rng_draw(&s) % 3);
    uint32_t c = (i % 7 == 0) ? 0x6A5D3Au : ((i % 5 == 0) ? 0x36584Au : 0x28473Bu);
    vg_circle(x, y, (float)r, c);
    if (heavy && (i % 4 == 0)) vg_circle(x + 4.0f, y + 3.0f, 1.0f, c);
  }
}

static void panel_knob(int cx, int cy, int r, float t, uint32_t cap, int selected)
{
  if (selected) vg_circle((float)cx, (float)cy, (float)(r + 8), C_GLOW);
  vg_circle((float)cx, (float)cy, (float)(r + 4), C_RIM);
  vg_circle((float)cx, (float)cy, (float)r, C_KNOB);
  vg_circle((float)cx, (float)cy, (float)r * 0.72f, 0x1D2521u);
  int n = r >= 40 ? 9 : (r >= 24 ? 8 : 7);
  for (int i = 0; i <= n; i++) {
    float q = 0.375f + 0.75f * (float)i / (float)n;
    float s = vd_sin(q), c = vd_sin(q + 0.25f);
    float r0 = (float)(r + 5);
    float r1 = (float)(r + 8 + ((i % 3) == 0 ? 2 : 0));
    vg_line(cx + c * r0, cy + s * r0, cx + c * r1, cy + s * r1, 1.2f,
            (float)i / (float)n <= t ? cap : C_TICK);
  }
  if (t > 0.015f) arc_ring((float)cx, (float)cy, r + 11, 6, 0.375f, 0.375f + 0.75f * t,
                           r >= 24 ? 3.5f : 2.4f, cap);
  {
    float q = 0.375f + 0.75f * t;
    float s = vd_sin(q), c = vd_sin(q + 0.25f);
    vg_line(cx + c * (float)r * 0.16f, cy + s * (float)r * 0.16f,
            cx + c * (float)r * 0.92f, cy + s * (float)r * 0.92f,
            r >= 24 ? 3.0f : 2.0f, cap);
    vg_circle(cx + c * (float)(r + 11), cy + s * (float)(r + 11), r >= 24 ? 4.0f : 2.5f, cap);
  }
  if (selected) {
    for (int i = 0; i < 4; i++) {
      float q = 0.125f + 0.25f * (float)i;
      vg_circle(cx + vd_sin(q + 0.25f) * (float)(r + 17),
                cy + vd_sin(q) * (float)(r + 17), 2.0f, cap);
    }
  }
}

static float normalized(int p)
{
  const vibe_param *d = &PARAMS[p];
  float v = vibe_param_get(p);
  float t = (v - d->min) / (d->max - d->min);
  if (!(t >= 0.0f)) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  return t;
}

static void organic_body(int cx, int cy, int R, int model, int active)
{
  float geom = vibe_param_get(P_GEOMETRY);
  float bri = vibe_param_get(P_BRIGHTNESS);
  float damp = vibe_param_get(P_DAMPING);
  uint32_t f = active ? (vibe_frames() & 0xfffff) : 0u;
  float ph = (float)f * 0.000007f;

  vg_circle((float)cx, (float)cy, (float)(R + 14), 0x0A0F0Eu);
  vg_circle((float)cx, (float)cy, (float)R, 0x0F1614u);
  vg_circle((float)cx, (float)cy, (float)(R * 72 / 100), 0x111916u);

  // irregular breathing rings
  for (int j = 0; j < 3; j++) {
    float rr = (float)R * (0.30f + 0.19f * (float)j);
    float amp = (2.0f + 6.0f * geom + 3.0f * bri) * (0.5f + 0.25f * (float)j);
    float a0 = ph + (float)j * 0.31f;
    uint32_t col = (j == 1) ? 0x6B4A24u : ((j == 3) ? 0x24534Au : 0x3C3320u);
    if (active) col = (j == 1) ? C_AMBER : ((j == 3) ? 0x2C7A6Au : 0x8A6B36u);
    float px = 0.0f, py = 0.0f;
    for (int i = 0; i <= 14; i++) {
      float t = (float)i / 14.0f;
      float q = t + a0;
      float rad = rr + amp * vd_sin(q * 3.0f + (float)j * 0.17f) + amp * 0.5f * vd_sin(q * 5.0f);
      float x = (float)cx + vd_sin(q + 0.25f) * rad;
      float y = (float)cy + vd_sin(q) * rad;
      if (i) vg_line(px, py, x, y, j == 1 ? 2.2f : 1.3f, col);
      px = x; py = y;
    }
  }

  if (model == 0) {
    // modal filaments: a dandelion of partials
    int n = 12;
    for (int i = 0; i < n; i++) {
      float q = (float)i / (float)n;
      float sv = vd_sin(q * 4.0f + ph * 2.0f + geom * 2.0f);
      if (sv < 0.0f) sv = -sv;
      float len = (float)R * (0.42f + 0.42f * sv);
      float x0 = (float)cx + vd_sin(q + 0.25f) * (float)R * 0.18f;
      float y0 = (float)cy + vd_sin(q) * (float)R * 0.18f;
      float x1 = (float)cx + vd_sin(q + 0.25f) * len;
      float y1 = (float)cy + vd_sin(q) * len;
      uint32_t col = (i % 5 == 0) ? C_GOLD : ((i % 3 == 0) ? 0x9A6A2Eu : 0x6B4A24u);
      if (active) col = (i % 5 == 0) ? C_GOLD : C_AMBER;
      vg_line(x0, y0, x1, y1, active ? 2.0f : 1.4f, col);
      vg_circle(x1, y1, active ? 2.6f : 1.8f, col);
    }
  } else {
    // string / strings: five vibrating filaments
    int n = model == 1 ? 5 : 5;
    for (int k = 0; k < n; k++) {
      float y0 = (float)cy + ((float)k - 2.0f) * (float)R * 0.24f;
      float amp = (model == 1 ? 1.0f : 0.55f) * (2.5f + 9.0f * bri) * (1.0f - 0.3f * damp);
      float px = 0.0f, py = 0.0f;
      for (int i = 0; i <= 8; i++) {
        float t = (float)i / 8.0f;
        float x = (float)cx - (float)R * 0.82f + t * (float)R * 1.64f;
        float y = y0 + amp * vd_sin(t * 1.6f + ph * 2.0f + (float)k * 0.19f) * vd_sin(t * 0.5f);
        if (i) vg_line(px, py, x, y, active ? 2.2f : 1.3f, k == 2 ? C_TEAL : 0x2D6E64u);
        px = x; py = y;
      }
    }
  }
  if (active) {
    for (int i = 0; i < 4; i++) {
      float q = (float)i / 4.0f + ph * 0.7f;
      vg_circle((float)cx + vd_sin(q + 0.25f) * (float)R * 0.9f,
                (float)cy + vd_sin(q) * (float)R * 0.9f, 2.0f, i % 2 ? C_TEAL : C_GOLD);
    }
  }
}

static void organic_play(int cx, int cy, int r, int lat, int gate)
{
  uint32_t col = lat ? C_PINK : (gate ? C_TEAL : C_CAP);
  vg_circle((float)cx, (float)cy, (float)(r + (r >= 30 ? 9 : 5)), C_GLOW);
  arc_ring((float)cx, (float)cy, r + (r >= 30 ? 5 : 3), 14, 0.0f, 1.0f, 1.5f, col);
  vg_circle((float)cx, (float)cy, (float)r, C_KNOB);
  vg_circle((float)cx, (float)cy, (float)r * 0.72f, 0x1D2521u);
  if (lat) vg_rect(cx - r * 27 / 100, cy - r * 27 / 100, r * 54 / 100, r * 54 / 100, col);
  else vg_tri((float)(cx - r * 25 / 100), (float)(cy - r * 36 / 100), (float)(cx + r * 42 / 100),
              (float)cy, (float)(cx - r * 25 / 100), (float)(cy + r * 36 / 100), col);
}

static uint32_t page_accent(int pg)
{
  switch (pg) {
    case 1: return C_PINK;
    case 2: return C_TEAL;
    case 3: return C_BLUE;
    case 4: return C_GOLD;
    case 5: return C_CAP;
    default: return C_AMBER;
  }
}

static void draw_device_panel(void)
{
  organic_bg(VIBE_SCREEN_W, VIBE_SCREEN_H, 11, 0);
  char nb[8], vb[24];
  int model = (int)(vibe_param_get(P_MODEL) + 0.5f);
  if (model < 0) model = 0; else if (model > 2) model = 2;
  float me = clean(meter_exciter), mr = clean(meter_resonator);
  if (me < 0.0f) me = 0.0f; if (me > 1.0f) me = 1.0f;
  if (mr < 0.0f) mr = 0.0f; if (mr > 1.0f) mr = 1.0f;
  uint32_t accent = page_accent(page);

  // header: name big, play orb, note, model
  vg_text("RESONANT BODY", 8, 3, VG_BIG, C_INK, VG_LEFT);
  organic_play(196, 18, 10, g_latch ? 1 : 0, vis_gate ? 1 : 0);
  note_name(vis_note >= 0 ? vis_note : current_note, nb);
  vg_text(nb, 398, 8, VG_SMALL, vis_gate ? C_TEAL : C_MUTE, VG_RIGHT);
  vg_text(MODEL_CHOICES[model], 472, 8, VG_SMALL, C_AMBER, VG_RIGHT);

  // K1-K6 section tabs
  for (int i = 0; i < PAGE_COUNT; i++) {
    int x = i * 80;
    int on = i == page;
    uint32_t box = on ? accent : C_BG2;
    vg_round(x + 2, 32, 76, 22, 8, box);
    vg_text(PAGE_TABS[i], x + 40, 37, VG_SMALL, on ? C_BG : C_MUTE, VG_CENTER);
  }

  // encoder 1-4 columns: the four values shown above F1-F6
  for (int i = 0; i < 4; i++) {
    int cx = 67 + i * 115;
    int p = PAGES[page][i];
    if (p < 0) continue;
    edit_vals[p] = vibe_param_get(p);
    vg_text(PANEL_LABEL[p], cx, 60, VG_SMALL, label_color(p), VG_CENTER);
  panel_knob(cx, 116, 26, normalized(p), cap_color(p), sel == p);
  param_value_text(p, vb);
  vg_text(vb, cx, 155, VG_BIG, sel == p ? label_color(p) : C_INK, VG_CENTER);
  }

  // bottom panel: living body, meters, 4x4 pads
  organic_body(68, 228, 30, model, vis_gate || me > 0.02f || mr > 0.02f);
  vg_text("EXCITER", 110, 196, VG_SMALL, C_MUTE, VG_LEFT);
  vg_round(178, 198, 160, 8, 4, C_TICK);
  if (me > 0.0f) vg_round(178, 198, (int)(160.0f * me), 8, 4, C_BLUE);
  vg_text("RESONATOR", 110, 220, VG_SMALL, C_MUTE, VG_LEFT);
  vg_round(178, 222, 160, 8, 4, C_TICK);
  if (mr > 0.0f) vg_round(178, 222, (int)(160.0f * mr), 8, 4, C_AMBER);

  vg_text("PADS 1-16", DEV_PAD_X0, 186, VG_SMALL, C_MUTE, VG_LEFT);
  for (int i = 0; i < 16; i++) {
    int gx = DEV_PAD_X0 + (i % 4) * (DEV_PAD_CW + DEV_PAD_GAP);
    int gy = DEV_PAD_Y0 + (i / 4) * (DEV_PAD_CH + DEV_PAD_GAP);
    int on = pad_on[i] != 0;
    vg_round(gx, gy, 26, 16, 4, on ? PAD_COL[i % 4] : C_BG2);
    char nn[8]; note_name(48 + i, nn);
    vg_text(nn, gx + 13, gy + 1, VG_SMALL, on ? C_BG : C_MUTE, VG_CENTER);
  }

  // F1-F6 captions (contextual actions)
  static const char *const FK[6] = { "MODEL", "HOLD", "STOP", "RESET", "PREV", "NEXT" };
  for (int i = 0; i < 6; i++) {
    int x = i * 80;
    uint32_t box = C_BG2;
    if (i == 1 && g_latch) box = 0x3A2A32u;
    vg_round(x + 2, 284, 76, 30, 10, box);
    const char *cap = FK[i];
    if (i == 1 && g_latch) cap = "RELEASE";
    uint32_t col = C_INK;
    if (i == 1 && g_latch) col = C_PINK;
    if (i == 0) col = C_AMBER;
    vg_text(cap, x + 40, 292, VG_SMALL, col, VG_CENTER);
  }

  // LED rings
  for (int i = 0; i < 4; i++) {
    int p = PAGES[page][i];
    if (p >= 0) vibe_led_ring(VE_1 + i, normalized(p), 0);
  }
  vibe_led_ring(VE_A, normalized(P_VOLUME), 0);
  vibe_led_ring(VE_B, normalized(sel), 0);

  // FOCUS: play orb, K tabs, 4 values, F keys
  vf_begin();
  vf_button(100, 184, 9, 24, 18);
  vf_button(101, 425, 7, 50, 16);
  for (int i = 0; i < PAGE_COUNT; i++) vf_key(VB_K1 + i, i * 80 + 6, 35, 68, 18);
  for (int i = 0; i < 4; i++) {
    int p = PAGES[page][i];
    if (p < 0) continue;
    const vibe_param *d = &PARAMS[p];
  float step = d->steps > 0 ? (d->max - d->min) / (float)(d->steps > 1 ? d->steps - 1 : 1) : (d->max - d->min) / 100.0f;
  vf_value(p, 13 + i * 115, 59, 109, 122, &edit_vals[p], d->min, d->max, step);
  }
  for (int i = 0; i < 6; i++) vf_key(VB_F1 + i, i * 80 + 6, 288, 68, 22);
  vf_end(accent);
}

void vibe_on_draw(uint16_t *fb)
{
  (void)fb;
  service_pad_tap();
  if (help) {
    vf_begin(); vf_end(0);
    vg_controls(PAGE_NAMES[page], HELP_ROWS, HELP_N);
    return;
  }
  draw_device_panel();
}

static void draw_stage_panel(void)
{
  organic_bg(STAGE_W, STAGE_H, 23, 1);
  int model = (int)(vibe_param_get(P_MODEL) + 0.5f);
  if (model < 0) model = 0; else if (model > 2) model = 2;
  float geom = vibe_param_get(P_GEOMETRY);
  float bri = vibe_param_get(P_BRIGHTNESS);
  float damp = vibe_param_get(P_DAMPING);
  float me = clean(meter_exciter), mr = clean(meter_resonator);
  if (me < 0.0f) me = 0.0f; if (me > 1.0f) me = 1.0f;
  if (mr < 0.0f) mr = 0.0f; if (mr > 1.0f) mr = 1.0f;

  vg_text("RESONANT BODY", 36, 18, VG_BIG | VG_X2, C_INK, VG_LEFT);
  vg_round(STAGE_BADGE_X, STAGE_BADGE_Y, STAGE_BADGE_W, STAGE_BADGE_H, 20, C_BG2);
  vg_text(MODEL_CHOICES[model], STAGE_BADGE_X + STAGE_BADGE_W / 2, STAGE_BADGE_Y + 9,
          VG_MED | VG_X2, C_AMBER, VG_CENTER);


  // living resonant body in the middle
  organic_body(480, 240, 92, model, vis_gate || me > 0.02f || mr > 0.02f);

  // PLAY orb at the bottom centre
  organic_play(480, 450, 34, g_latch ? 1 : 0, vis_gate ? 1 : 0);
  vg_text(g_latch ? "HOLD" : "PLAY", 480, 496, VG_SMALL, g_latch ? C_PINK : C_MUTE, VG_CENTER);

  for (int i = 0; i < STAGE_PANEL_N; i++) {
    const KnobDef *k = &STAGE_PANEL[i];
    edit_vals[k->p] = vibe_param_get(k->p);
    panel_knob(k->cx, k->cy, k->r, normalized(k->p), cap_color(k->p), sel == k->p);
    int font = k->r >= 40 ? (VG_MED | VG_X2) : VG_SMALL;
    vg_text(PANEL_LABEL[k->p], k->cx, k->cy + k->r + 8, font, label_color(k->p), VG_CENTER);
  }

  // footer: selected value left, compact meters centre, hint right
  char vbuf[16];
  param_value_text(sel, vbuf);
  int lw = vg_text_width(PANEL_LABEL[sel], VG_MED);
  vg_text(PANEL_LABEL[sel], 36, 514, VG_MED, label_color(sel), VG_LEFT);
  vg_text(vbuf, 36 + lw + 10, 514, VG_MED, C_INK, VG_LEFT);
  vg_text("EXC", 360, 516, VG_SMALL, C_MUTE, VG_LEFT);
  vg_rect(392, 521, 80, 5, C_TICK);
  if (me > 0.0f) vg_rect(392, 521, (int)(80.0f * me), 5, C_BLUE);
  vg_text("RES", 492, 516, VG_SMALL, C_MUTE, VG_LEFT);
  vg_rect(524, 521, 80, 5, C_TICK);
  if (mr > 0.0f) vg_rect(524, 521, (int)(80.0f * mr), 5, C_AMBER);
  vg_text("DRAG KNOBS · PLAY · MODEL", 924, 516, VG_SMALL, C_MUTE, VG_RIGHT);
  (void)geom; (void)bri; (void)damp;
}

static void draw_stage_help(void)
{
  vg_clear(0x0A1110);
  vg_text("CONTROLS", 40, 20, VG_BIG | VG_X2, C_AMBER, VG_LEFT);
  vg_text(PAGE_NAMES[page], 300, 28, VG_MED | VG_X2, C_INK, VG_LEFT);
  vg_text("HOME / RETURN back", 920, 28, VG_MED, C_MUTE, VG_RIGHT);
  vg_line(40, 78, 920, 78, 1.0f, C_LINE);
  int per = 6;
  for (int i = 0; i < HELP_N && i < 12; i++) {
    int col = i / per, row = i % per;
    int x = 40 + col * 460;
    int y = 104 + row * 62;
    vg_round(x, y, 430, 46, 8, C_BG2);
    vg_text(HELP_ROWS[2 * i], x + 12, y + 4, VG_SMALL, C_MUTE, VG_LEFT);
    vg_text(HELP_ROWS[2 * i + 1], x + 12, y + 22, VG_MED, C_INK, VG_LEFT);
  }
}

void vibe_on_stage(uint16_t *fb, int w, int h)
{
  (void)fb; (void)w; (void)h;
  service_pad_tap();
  if (help) { draw_stage_help(); return; }
  if (vf_editing()) {
    int f = vf_focus();
    if (f >= 0 && f < P_COUNT) sel = f;
  }
  draw_stage_panel();
}
