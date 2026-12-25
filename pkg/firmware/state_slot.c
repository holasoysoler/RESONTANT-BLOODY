// SPDX-License-Identifier: MIT
// Persistent slot for the firmware's Blood state handle (the VIBE FM host calls exports without a context pointer).
#include <stdint.h>

static uint64_t resonant_body_state_handle;

uint64_t resonant_body_state_get(void) { return resonant_body_state_handle; }
void resonant_body_state_set(uint64_t handle) { resonant_body_state_handle = handle; }
