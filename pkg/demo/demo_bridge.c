// SPDX-License-Identifier: MIT
// Native bridge from the demo tools to the compiled-in RESONANT BODY firmware (VIBE FM SDK C glue).
#include "../firmware/sdk/include/vibe.h"
#include "../firmware/sdk/include/vibe_gfx.h"
#include <stddef.h>
#include <stdint.h>

// On native x86_64 Blood's Option<Ptr<T>> is 16 bytes, so the wasm-shaped exports cannot be called
// directly by the SDK C glue; it calls these C callbacks, which forward to the raw-address Blood
// exports (blood_demo_*). The SDK C file is compiled with -Dvibe_on_*=fw_cb_* for this build.
extern void real_on_init(float sr) __asm__("vibe_on_init");
extern void real_demo_event(uint64_t addr) __asm__("blood_demo_event");
extern void real_demo_audio(uint64_t in, uint64_t out_l, uint64_t out_r, int frames) __asm__("blood_demo_audio");
extern void real_demo_draw(uint64_t fb) __asm__("blood_demo_draw");
extern void real_demo_stage(uint64_t fb, int w, int h) __asm__("blood_demo_stage");

void fw_cb_init(float sr) { real_on_init(sr); }
void fw_cb_event(const vibe_event *e) { real_demo_event((uint64_t)(uintptr_t)e); }
void fw_cb_audio(const float *in, float *out_l, float *out_r, int frames) {
  real_demo_audio((uint64_t)(uintptr_t)in, (uint64_t)(uintptr_t)out_l, (uint64_t)(uintptr_t)out_r, frames);
}
void fw_cb_draw(uint16_t *fb) { real_demo_draw((uint64_t)(uintptr_t)fb); }
void fw_cb_stage(uint16_t *fb, int w, int h) { real_demo_stage((uint64_t)(uintptr_t)fb, w, h); }

void vibe_wasm_init(float sr);
void vibe_wasm_event(int type, int id, int down, float value, int midi);
void vibe_wasm_param_set(int i, float v);
void vibe_wasm_audio(int frames, int has_input);
float *vibe_wasm_io(void);
uint16_t *vibe_wasm_draw(void);
uint16_t *vibe_wasm_stage_draw(void);

void db_wasm_init(float sr) { vibe_wasm_init(sr); }

void db_wasm_event(int type, int id, int down, float value, int midi) {
  vibe_wasm_event(type, id, down, value, midi);
}

void db_wasm_param_set(int i, float v) { vibe_wasm_param_set(i, v); }

void db_wasm_audio(int frames, int has_input, float *out_l, size_t out_l_len, float *out_r, size_t out_r_len) {
  (void)out_l_len;
  (void)out_r_len;
  vibe_wasm_audio(frames, has_input);
  const float *io = vibe_wasm_io();
  for (int i = 0; i < frames; i++) {
    out_l[i] = io[VIBE_MAX_BLOCK + i];
    out_r[i] = io[2 * VIBE_MAX_BLOCK + i];
  }
}

void db_stage_frame(uint16_t *dst, size_t len) {
  (void)vibe_wasm_draw();
  uint16_t *fb = vibe_wasm_stage_draw();
  if (!fb) return;
  size_t n = len < 960u * 540u ? len : 960u * 540u;
  for (size_t i = 0; i < n; i++) dst[i] = fb[i];
}

// Multiple independent firmware instances for the demo stems. Each engine owns its own firmware
// State box and its own 23 parameter values (the VIBE SDK keeps parameter values in globals, while
// the Blood firmware keeps engine/audio state in a heap box referenced by resonant_body_state_*).
#define DB_MAX_ENGINES 32
#define DB_P_COUNT 23

extern uint64_t resonant_body_state_get(void);
extern void resonant_body_state_set(uint64_t h);
extern void vibe_param_set(int i, float v);
extern float vibe_wasm_param_value(int i);

static uint64_t g_eng_state[DB_MAX_ENGINES];
static float g_eng_pval[DB_MAX_ENGINES][DB_P_COUNT];
static float g_live_pval[DB_P_COUNT];
static int g_eng_count;
static int g_eng_live;

int db_engine_create(void) {
  if (g_eng_count >= DB_MAX_ENGINES) return -1;
  resonant_body_state_set(0);
  vibe_wasm_init(48000.0f);
  int e = g_eng_count++;
  g_eng_state[e] = resonant_body_state_get();
  for (int i = 0; i < DB_P_COUNT; i++) {
    float v = vibe_wasm_param_value(i);
    g_eng_pval[e][i] = v;
    g_live_pval[i] = v;
  }
  g_eng_live = 1;
  return e;
}

static void engine_activate(int e) {
  if (e < 0 || e >= g_eng_count) return;
  resonant_body_state_set(g_eng_state[e]);
  for (int i = 0; i < DB_P_COUNT; i++) {
    float want = g_eng_pval[e][i];
    if (!g_eng_live || g_live_pval[i] != want) {
      vibe_param_set(i, want);
      g_live_pval[i] = want;
    }
  }
  g_eng_live = 1;
}

static void engine_capture(int e) {
  for (int i = 0; i < DB_P_COUNT; i++) {
    float v = vibe_wasm_param_value(i);
    g_eng_pval[e][i] = v;
    g_live_pval[i] = v;
  }
}

void db_engine_param_set(int e, int i, float v) {
  engine_activate(e);
  vibe_wasm_param_set(i, v);
  engine_capture(e);
}

void db_engine_event(int e, int type, int id, int down, float value, int midi) {
  engine_activate(e);
  vibe_wasm_event(type, id, down, value, midi);
  engine_capture(e);
}

void db_engine_audio(int e, int frames, int has_input, float *out_l, size_t out_l_len, float *out_r, size_t out_r_len) {
  (void)out_l_len;
  (void)out_r_len;
  engine_activate(e);
  vibe_wasm_audio(frames, has_input);
  const float *io = vibe_wasm_io();
  for (int i = 0; i < frames; i++) {
    out_l[i] = io[VIBE_MAX_BLOCK + i];
    out_r[i] = io[2 * VIBE_MAX_BLOCK + i];
  }
}

void db_engine_stage_frame_bytes(int e, uint8_t *dst, size_t len) {
  engine_activate(e);
  (void)vibe_wasm_draw();
  uint16_t *fb = vibe_wasm_stage_draw();
  if (!fb) return;
  size_t n = len / 2u < 960u * 540u ? len / 2u : 960u * 540u;
  for (size_t i = 0; i < n; i++) {
    uint16_t v = fb[i];
    dst[2u * i] = (uint8_t)(v & 0xffu);
    dst[2u * i + 1u] = (uint8_t)(v >> 8);
  }
  engine_capture(e);
}
