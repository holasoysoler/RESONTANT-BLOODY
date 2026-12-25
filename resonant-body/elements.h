// SPDX-License-Identifier: MIT
// C port of Mutable Instruments Elements DSP (MIT, Emilie Gillet).
#ifndef ELEMENTS_C_H_
#define ELEMENTS_C_H_

#include <stdint.h>
#include <stddef.h>

#define ELEMENTS_SAMPLE_RATE 32000
#define ELEMENTS_BLOCK_SIZE 16

enum ExciterModel {
  EXCITER_MODEL_GRANULAR_SAMPLE_PLAYER = 0,
  EXCITER_MODEL_SAMPLE_PLAYER = 1,
  EXCITER_MODEL_MALLET = 2,
  EXCITER_MODEL_PLECTRUM = 3,
  EXCITER_MODEL_PARTICLES = 4,
  EXCITER_MODEL_FLOW = 5,
  EXCITER_MODEL_NOISE = 6
};

enum ResonatorModel {
  RESONATOR_MODEL_MODAL = 0,
  RESONATOR_MODEL_STRING = 1,
  RESONATOR_MODEL_STRINGS = 2
};

typedef struct {
  float exciter_envelope_shape;
  float exciter_bow_level;
  float exciter_bow_timbre;
  float exciter_blow_level;
  float exciter_blow_meta;
  float exciter_blow_timbre;
  float exciter_strike_level;
  float exciter_strike_meta;
  float exciter_strike_timbre;
  float exciter_signature;
  float resonator_geometry;
  float resonator_brightness;
  float resonator_damping;
  float resonator_position;
  float resonator_modulation_frequency;
  float resonator_modulation_offset;
  float reverb_diffusion;
  float reverb_lp;
  float space;
  float modulation_frequency;
} ElementsPatch;

typedef struct {
  int gate;
  float note;
  float modulation;
  float strength;
} ElementsPerformanceState;

void elements_init(void);
ElementsPatch* elements_patch(void);
void elements_set_resonator_model(int model);
int elements_resonator_model(void);
void elements_seed(uint32_t seed);
void elements_panic(void);
void elements_retrigger(void);
void elements_process(
    const ElementsPerformanceState* performance_state,
    const float* blow_in,
    const float* strike_in,
    float* main_out,
    float* aux_out,
    size_t size);
float elements_exciter_level(void);
float elements_resonator_level(void);
float elements_raw_resonator_level(void);

#endif
