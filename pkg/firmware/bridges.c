// SPDX-License-Identifier: MIT
// Thin C ABI adapters between the Blood firmware and the VIBE FM SDK (Apache-2.0, sdk/).
// Only shapes the Blood <-> C boundary cannot express directly: slice (ptr, len) wrappers,
// an out-parameter, and assembling the SDK's static parameter/group/help tables.
#include "vibe.h"
#include "vibe_gfx.h"
#include <stddef.h>
#include <stdint.h>

void br_vibe_stage(uint16_t *fb, size_t len, int w, int h, uint32_t bg, int flags) {
  (void)len;
  (void)vibe_stage(fb, w, h, bg, flags);
}

void br_vf_value(int id, int x, int y, int w, int h, float *value, size_t len, float lo, float hi, float step) {
  (void)len;
  vf_value(id, x, y, w, h, value, lo, hi, step);
}

int64_t br_vf_event(const vibe_event *e) {
  int id = 0;
  int r = vf_event(e, &id);
  return ((int64_t)r << 32) | (uint32_t)id;
}

static vibe_param g_params[VIBE_MAX_PARAMS];
static int g_nparams;
static const char *g_groups[VIBE_MAX_PARAMS];
static const char *g_choices[VIBE_MAX_PARAMS][4];

void br_params_begin(void) { g_nparams = 0; }

void br_param_add(const char *id, const char *name, float mn, float mx, float def,
                  const char *unit, int steps, const char *c0, const char *c1, const char *c2) {
  if (g_nparams >= VIBE_MAX_PARAMS) return;
  int i = g_nparams++;
  g_params[i].id = id;
  g_params[i].name = name;
  g_params[i].min = mn;
  g_params[i].max = mx;
  g_params[i].def = def;
  g_params[i].unit = unit;
  g_params[i].steps = steps;
  if (steps > 0) {
    g_choices[i][0] = c0;
    g_choices[i][1] = c1;
    g_choices[i][2] = c2;
    g_choices[i][3] = 0;
    g_params[i].choices = g_choices[i];
  } else {
    g_params[i].choices = 0;
  }
}

int br_params_commit(void) { return vibe_params(g_params, g_nparams); }

void br_group_add(int i, const char *g) { if (i >= 0 && i < VIBE_MAX_PARAMS) g_groups[i] = g; }

void br_groups_commit(int n) { if (n > 0) vibe_param_groups(g_groups); }

static const char *g_help_rows[44];

void br_help_set(int i, const char *name, const char *desc) {
  if (i >= 0 && i < 22) {
    g_help_rows[2 * i] = name;
    g_help_rows[2 * i + 1] = desc;
  }
}

void br_vg_controls(const char *title, int n) { vg_controls(title, g_help_rows, n); }

float br_input_at(int input, int idx) {
  const float *p = vibe_input(input);
  return p ? p[idx] : 0.0f;
}

void br_vg_text_bytes(const uint8_t *bytes, size_t len, int x, int y, int font, uint32_t rgb, int align) {
  char buf[64];
  size_t n = len < sizeof buf - 1 ? len : sizeof buf - 1;
  for (size_t i = 0; i < n; i++) buf[i] = (char)bytes[i];
  buf[n] = 0;
  (void)vg_text(buf, x, y, font, rgb, align);
}
