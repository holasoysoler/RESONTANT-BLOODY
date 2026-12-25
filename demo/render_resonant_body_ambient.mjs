#!/usr/bin/env node
// Generative ambient performance on the real RESONANT BODY firmware (WASM).
// Drone/feedback, two wind layers, sparse generative plucks and grain bursts.
// Captures the real Resonant Body stage (960x540 RGB565) at 30 fps.
import fs from 'fs';
import { spawn } from 'child_process';

const ROOT = '/home/soler/orca/workspaces/REA/Elements';
const WASM = `${ROOT}/resonant-body/release/resonant-body.wasm`;
const OUT_DIR = `${ROOT}/demo`;

const SR = 48000;
const BLOCK = 128;
const FPS = 30;
const DURATION = 60.0;
const NFRAMES = Math.round(DURATION * FPS);
const SEED = 20261224;

const P = {
  ENV_SHAPE: 0, BOW_LEVEL: 1, BLOW_LEVEL: 2, STRIKE_LEVEL: 3,
  COARSE: 4, FINE: 5, FM: 6,
  BLOW_META: 7, STRIKE_META: 8,
  BOW_TIMBRE: 9, BLOW_TIMBRE: 10, STRIKE_TIMBRE: 11,
  GEOMETRY: 12, BRIGHTNESS: 13, DAMPING: 14, POSITION: 15,
  SPACE: 16, MODEL: 17, MOD_RATE: 18, MOD_OFFSET: 19,
  REVERB_DIFFUSION: 20, REVERB_LP: 21, VOLUME: 22,
};

const SECTIONS = [
  { name: 'DRIFT I', start: 0, end: 15 },
  { name: 'DRIFT II', start: 15, end: 30 },
  { name: 'DRIFT III', start: 30, end: 45 },
  { name: 'DISSOLVE', start: 45, end: 60 },
];
const secAt = (t) => {
  for (let i = 0; i < SECTIONS.length; i++) {
    if (t >= SECTIONS[i].start && t < SECTIONS[i].end) return i;
  }
  return SECTIONS.length - 1;
};

function mulberry32(a) {
  return function () {
    a |= 0;
    a = (a + 0x6D2B79F5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}
class Engine {
  constructor(name) {
    this.name = name;
    const mod = new WebAssembly.Module(fs.readFileSync(WASM));
    this.inst = new WebAssembly.Instance(mod, {
      env: {
        vibe_host_log() {},
        vibe_host_request() {},
        vibe_host_store() { return -1; },
        vibe_host_media() { return -1; },
      },
    });
    this.e = this.inst.exports;
    this.e.vibe_wasm_init(SR);
  }
  param(i, v) { this.e.vibe_wasm_param_set(i, v); }
  setParams(obj) { for (const [k, v] of Object.entries(obj)) this.param(P[k], v); }
  note(note, on, vel = 0.0) { this.e.vibe_wasm_event(9, note, on ? 1 : 0, vel, 0); }
  process(block) {
    this.e.vibe_wasm_audio(block, 0);
    const io = new Float32Array(this.e.memory.buffer, this.e.vibe_wasm_io(), 256 * 3);
    return { l: io.subarray(256, 256 + block), r: io.subarray(512, 512 + block) };
  }
  stageDraw() {
    this.e.vibe_wasm_draw();
    const ptr = this.e.vibe_wasm_stage_draw();
    const info = this.e.vibe_wasm_stage_info();
    const dv = new DataView(this.e.memory.buffer);
    const w = dv.getUint16(info, true), h = dv.getUint16(info + 2, true);
    return new Uint8Array(this.e.memory.buffer, ptr, w * h * 2);
  }
}

function genCurve(fn, step = 0.5) {
  const pts = [];
  for (let t = 0; t <= DURATION + 1e-9; t += step) {
    pts.push([Math.min(DURATION, t), fn(t)]);
  }
  return pts;
}
function evalCurve(points, t) {
  if (t <= points[0][0]) return points[0][1];
  const last = points[points.length - 1];
  if (t >= last[0]) return last[1];
  for (let i = 0; i < points.length - 1; i++) {
    const a = points[i], b = points[i + 1];
    if (t >= a[0] && t <= b[0]) {
      const u = b[0] === a[0] ? 1 : (t - a[0]) / (b[0] - a[0]);
      return a[1] + (b[1] - a[1]) * u;
    }
  }
  return last[1];
}
function buildSmooth(engine, curves) {
  const state = new Map();
  return function update(t, force) {
    for (const [name, points] of Object.entries(curves)) {
      const idx = P[name];
      const target = evalCurve(points, t);
      const prev = state.has(idx) ? state.get(idx) : -999;
      if (force || Math.abs(target - prev) > 0.0012) {
        engine.param(idx, target);
        state.set(idx, target);
      }
    }
  };
}

const events = new Map();
const stageEvents = [];
function schedule(eng, t, fn) {
  if (!events.has(eng)) events.set(eng, []);
  events.get(eng).push({ t, fn });
}
function scheduleNote(eng, t, note, on, vel) {
  schedule(eng, t, () => engines[eng].note(note, on, vel));
}
function scheduleParam(eng, t, name, value) {
  schedule(eng, t, () => engines[eng].param(P[name], value));
}
function scheduleStageClick(t, x, y) {
  stageEvents.push({ t, x, y });
}

const engines = {};
for (const name of ['stage', 'wind_low', 'wind_high', 'feedback', 'deep',
                    'pluck_lo', 'pluck_hi', 'string_pluck', 'grains']) {
  engines[name] = new Engine(name);
}

// ---- base patches -------------------------------------------------------------------------------------------
engines.stage.setParams({
  MODEL: 1, // STRING: bowed feedback drone
  ENV_SHAPE: 0.66, BOW_LEVEL: 0.34, BOW_TIMBRE: 0.42,
  BLOW_LEVEL: 0.0, BLOW_META: 0.5, BLOW_TIMBRE: 0.5,
  STRIKE_LEVEL: 0.28, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.42,
  COARSE: 0.0, FINE: 0.0, FM: 0.10,
  GEOMETRY: 0.10, BRIGHTNESS: 0.46, DAMPING: 0.56, POSITION: 0.40,
  SPACE: 0.98, MOD_RATE: 0.35, MOD_OFFSET: 0.35,
  REVERB_DIFFUSION: 0.66, REVERB_LP: 0.74, VOLUME: 0.55,
});

const stageCurves = {
  BOW_LEVEL: genCurve((t) => 0.32 + 0.12 * Math.sin(2 * Math.PI * t / 37) + 0.04 * Math.sin(2 * Math.PI * t / 11)),
  STRIKE_LEVEL: genCurve((t) => 0.26 + 0.08 * Math.sin(2 * Math.PI * t / 23 + 0.8)),
  STRIKE_META: genCurve((t) => 0.35 + 0.04 * Math.sin(2 * Math.PI * t / 29)),
  STRIKE_TIMBRE: genCurve((t) => 0.44 + 0.10 * Math.sin(2 * Math.PI * t / 19 + 0.3)),
  BOW_TIMBRE: genCurve((t) => 0.42 + 0.16 * Math.sin(2 * Math.PI * t / 31 + 1.1)),
  ENV_SHAPE: genCurve((t) => 0.66 + 0.05 * Math.sin(2 * Math.PI * t / 27)),
  FM: genCurve((t) => 0.10 + 0.10 * (0.5 + 0.5 * Math.sin(2 * Math.PI * t / 41))),
  GEOMETRY: genCurve((t) => t < 45
    ? 0.11 + 0.055 * Math.sin(2 * Math.PI * t / 21 + 0.4) + 0.03 * Math.sin(2 * Math.PI * t / 7.3)
    : 0.28 + 0.10 * Math.sin(2 * Math.PI * (t - 45) / 11 + 0.2)),
  BRIGHTNESS: genCurve((t) => t < 45
    ? 0.45 + 0.10 * Math.sin(2 * Math.PI * t / 23) + 0.05 * Math.sin(2 * Math.PI * t / 9.5) + 0.08 * (t / 45)
    : 0.55 + 0.10 * Math.sin(2 * Math.PI * (t - 45) / 13 + 0.7)),
  DAMPING: genCurve((t) => t < 45
    ? 0.56 + 0.055 * Math.sin(2 * Math.PI * t / 17 + 1.2) + 0.05 * (t / 45)
    : 0.46 + 0.05 * Math.sin(2 * Math.PI * (t - 45) / 12 + 0.4)),
  POSITION: genCurve((t) => 0.40 + 0.16 * Math.sin(2 * Math.PI * t / 25 + 0.7)),
  SPACE: [[0, 0.95], [8, 1.15], [16, 1.28], [24, 1.42], [31, 1.64],
          [34, 1.80], [45, 1.80], [47, 1.72], [52, 1.42], [57, 1.28], [60, 1.22]],
};
const updateStage = buildSmooth(engines.stage, stageCurves);

engines.wind_low.setParams({
  MODEL: 0, ENV_SHAPE: 0.74, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.82,
  BLOW_META: 0.48, BLOW_TIMBRE: 0.44,
  STRIKE_LEVEL: 0.0, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.4,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.66, BRIGHTNESS: 0.44, DAMPING: 0.30, POSITION: 0.50,
  SPACE: 1.30, MOD_RATE: 0.32, MOD_OFFSET: 0.35,
  REVERB_DIFFUSION: 0.66, REVERB_LP: 0.70, VOLUME: 0.62,
});
const updateWindLow = buildSmooth(engines.wind_low, {
  BLOW_META: genCurve((t) => 0.48 + 0.18 * Math.sin(2 * Math.PI * t / 43 + 0.5)),
  BLOW_TIMBRE: genCurve((t) => 0.45 + 0.14 * Math.sin(2 * Math.PI * t / 29 + 1.4)),
  GEOMETRY: genCurve((t) => 0.65 + 0.10 * Math.sin(2 * Math.PI * t / 33 + 0.8)),
  BRIGHTNESS: genCurve((t) => 0.43 + 0.09 * Math.sin(2 * Math.PI * t / 25 + 0.2)),
  DAMPING: genCurve((t) => 0.30 + 0.07 * Math.sin(2 * Math.PI * t / 37 + 2.0)),
  SPACE: genCurve((t) => 1.25 + 0.20 * Math.sin(2 * Math.PI * t / 47 - 0.5)),
  POSITION: genCurve((t) => 0.50 + 0.25 * Math.sin(2 * Math.PI * t / 31 + 1.0)),
});

engines.wind_high.setParams({
  MODEL: 0, ENV_SHAPE: 0.80, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.94,
  BLOW_META: 0.64, BLOW_TIMBRE: 0.68,
  STRIKE_LEVEL: 0.0, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.4,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.74, BRIGHTNESS: 0.64, DAMPING: 0.16, POSITION: 0.62,
  SPACE: 1.48, MOD_RATE: 0.40, MOD_OFFSET: 0.4,
  REVERB_DIFFUSION: 0.70, REVERB_LP: 0.72, VOLUME: 0.42,
});
const updateWindHigh = buildSmooth(engines.wind_high, {
  BLOW_META: genCurve((t) => 0.62 + 0.18 * Math.sin(2 * Math.PI * t / 39 + 1.7)),
  BLOW_TIMBRE: genCurve((t) => 0.66 + 0.10 * Math.sin(2 * Math.PI * t / 27 + 0.3)),
  GEOMETRY: genCurve((t) => 0.72 + 0.09 * Math.sin(2 * Math.PI * t / 35 + 2.1)),
  BRIGHTNESS: genCurve((t) => 0.62 + 0.09 * Math.sin(2 * Math.PI * t / 21 + 0.9)),
  DAMPING: genCurve((t) => 0.16 + 0.05 * Math.sin(2 * Math.PI * t / 33 + 0.1)),
  SPACE: genCurve((t) => 1.44 + 0.18 * Math.sin(2 * Math.PI * t / 41 + 1.2)),
  POSITION: genCurve((t) => 0.60 + 0.25 * Math.sin(2 * Math.PI * t / 29 + 2.4)),
});

engines.feedback.setParams({
  MODEL: 1, ENV_SHAPE: 0.70, BOW_LEVEL: 0.42, BOW_TIMBRE: 0.45,
  BLOW_LEVEL: 0.0, BLOW_META: 0.5, BLOW_TIMBRE: 0.5,
  STRIKE_LEVEL: 0.14, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.4,
  COARSE: 0.0, FINE: 0.0, FM: 0.12,
  GEOMETRY: 0.06, BRIGHTNESS: 0.48, DAMPING: 0.76, POSITION: 0.35,
  SPACE: 1.52, MOD_RATE: 0.28, MOD_OFFSET: 0.3,
  REVERB_DIFFUSION: 0.70, REVERB_LP: 0.76, VOLUME: 0.70,
});
const updateFeedback = buildSmooth(engines.feedback, {
  BOW_LEVEL: genCurve((t) => 0.34 + 0.20 * Math.sin(2 * Math.PI * t / 45 + 0.7)),
  BRIGHTNESS: genCurve((t) => 0.46 + 0.12 * Math.sin(2 * Math.PI * t / 35 + 1.3)),
  DAMPING: genCurve((t) => 0.74 + 0.06 * Math.sin(2 * Math.PI * t / 41 + 0.4)),
  GEOMETRY: genCurve((t) => 0.07 + 0.06 * Math.sin(2 * Math.PI * t / 37 + 2.0)),
  POSITION: genCurve((t) => 0.35 + 0.22 * Math.sin(2 * Math.PI * t / 33 + 0.9)),
  SPACE: genCurve((t) => 1.46 + 0.20 * Math.sin(2 * Math.PI * t / 43 + 0.2)),
});

engines.deep.setParams({
  MODEL: 0, ENV_SHAPE: 0.50, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.84, STRIKE_META: 0.30, STRIKE_TIMBRE: 0.22,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.14, BRIGHTNESS: 0.28, DAMPING: 0.42, POSITION: 0.25,
  SPACE: 0.88, MOD_RATE: 0.25, MOD_OFFSET: 0.25,
  REVERB_DIFFUSION: 0.60, REVERB_LP: 0.65, VOLUME: 0.36,
});

engines.pluck_lo.setParams({
  MODEL: 0, ENV_SHAPE: 0.20, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.82, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.48,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.25, BRIGHTNESS: 0.64, DAMPING: 0.38, POSITION: 0.40,
  SPACE: 1.26, MOD_RATE: 0.36, MOD_OFFSET: 0.3,
  REVERB_DIFFUSION: 0.66, REVERB_LP: 0.74, VOLUME: 0.58,
});
engines.pluck_hi.setParams({
  MODEL: 0, ENV_SHAPE: 0.19, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.76, STRIKE_META: 0.38, STRIKE_TIMBRE: 0.54,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.30, BRIGHTNESS: 0.72, DAMPING: 0.42, POSITION: 0.48,
  SPACE: 1.38, MOD_RATE: 0.40, MOD_OFFSET: 0.35,
  REVERB_DIFFUSION: 0.70, REVERB_LP: 0.76, VOLUME: 0.50,
});
engines.string_pluck.setParams({
  MODEL: 1, ENV_SHAPE: 0.22, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.86, STRIKE_META: 0.33, STRIKE_TIMBRE: 0.50,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.15, BRIGHTNESS: 0.70, DAMPING: 0.44, POSITION: 0.40,
  SPACE: 1.42, MOD_RATE: 0.38, MOD_OFFSET: 0.35,
  REVERB_DIFFUSION: 0.68, REVERB_LP: 0.76, VOLUME: 0.54,
});
engines.grains.setParams({
  MODEL: 0, ENV_SHAPE: 0.28, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.72, STRIKE_META: 0.70, STRIKE_TIMBRE: 0.60,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  GEOMETRY: 0.50, BRIGHTNESS: 0.76, DAMPING: 0.46, POSITION: 0.50,
  SPACE: 1.50, MOD_RATE: 0.42, MOD_OFFSET: 0.4,
  REVERB_DIFFUSION: 0.72, REVERB_LP: 0.78, VOLUME: 0.48,
});

// ---- score: drones and winds -------------------------------------------------------------------------------
// Stage / bowed-feedback drone
scheduleNote('stage', 0.05, 38, true, 0.7);
scheduleNote('stage', 14.50, 38, false, 0);
scheduleNote('stage', 14.00, 45, true, 0.65);
scheduleNote('stage', 28.50, 45, false, 0);
scheduleNote('stage', 28.00, 41, true, 0.7);
scheduleNote('stage', 42.50, 41, false, 0);
scheduleNote('stage', 42.00, 38, true, 0.72);
scheduleNote('stage', 56.50, 38, false, 0);
scheduleNote('stage', 56.00, 50, true, 0.62);
scheduleNote('stage', 59.90, 50, false, 0);
// Model switch visible on the real stage badge
scheduleParam('stage', 45.0, 'MODEL', 0);

// Low wind layer
scheduleNote('wind_low', 0.50, 38, true, 0.6);
scheduleNote('wind_low', 12.00, 38, false, 0);
scheduleNote('wind_low', 10.50, 45, true, 0.62);
scheduleNote('wind_low', 24.00, 45, false, 0);
scheduleNote('wind_low', 22.50, 41, true, 0.66);
scheduleNote('wind_low', 36.00, 41, false, 0);
scheduleNote('wind_low', 34.50, 38, true, 0.68);
scheduleNote('wind_low', 48.00, 38, false, 0);
scheduleNote('wind_low', 46.50, 45, true, 0.58);
scheduleNote('wind_low', 59.50, 45, false, 0);

// High wind layer
scheduleNote('wind_high', 3.00, 69, true, 0.55);
scheduleNote('wind_high', 15.00, 69, false, 0);
scheduleNote('wind_high', 13.50, 74, true, 0.58);
scheduleNote('wind_high', 27.00, 74, false, 0);
scheduleNote('wind_high', 25.50, 77, true, 0.62);
scheduleNote('wind_high', 40.00, 77, false, 0);
scheduleNote('wind_high', 38.50, 81, true, 0.58);
scheduleNote('wind_high', 51.00, 81, false, 0);
scheduleNote('wind_high', 49.50, 74, true, 0.52);
scheduleNote('wind_high', 58.80, 74, false, 0);

// Bowed feedback layer
scheduleNote('feedback', 14.50, 50, true, 0.6);
scheduleNote('feedback', 30.00, 50, false, 0);
scheduleNote('feedback', 28.50, 57, true, 0.62);
scheduleNote('feedback', 45.00, 57, false, 0);
scheduleNote('feedback', 43.50, 53, true, 0.58);
scheduleNote('feedback', 59.40, 53, false, 0);

// Deep sparse resonance
const deepEvents = [
  [4.0, 38, 2.4], [16.0, 33, 2.4], [27.0, 41, 2.4],
  [38.0, 38, 2.4], [49.0, 45, 2.4], [55.0, 38, 3.8],
];
for (const [t0, note, dur] of deepEvents) {
  scheduleNote('deep', t0, note, true, 0.7);
  scheduleNote('deep', t0 + dur, note, false, 0);
}

// ---- score: generative plucks and grains --------------------------------------------------------------------
const SCALES = {
  low: [50, 53, 55, 57, 60, 62, 65, 67, 69, 72],
  high: [69, 72, 74, 77, 79, 81, 84, 86],
  string: [50, 53, 57, 60, 62, 65, 69, 72, 74],
  grains: [50, 55, 60, 62, 65, 69, 74],
};
const COUNTS = {
  pluck_lo: [5, 7, 8, 4],
  pluck_hi: [2, 5, 7, 4],
  string_pluck: [3, 4, 5, 3],
  grains: [2, 6, 8, 4],
};

function generateSparse(eng, seed, scale, baseParams, randomizer, durRange) {
  const rng = mulberry32(seed);
  const counts = COUNTS[eng];
  for (let si = 0; si < SECTIONS.length; si++) {
    const s = SECTIONS[si];
    const n = counts[si];
    const span = s.end - s.start - 0.6;
    for (let k = 0; k < n; k++) {
      const jitter = (k + 0.08 + rng() * 0.84) / n;
      const t = s.start + 0.25 + jitter * span;
      const note = scale[Math.floor(rng() * scale.length)];
      const vel = 0.36 + rng() * 0.44;
      const dur = durRange[0] + rng() * (durRange[1] - durRange[0]);
      const params = randomizer(rng, baseParams);
      for (const [k2, v] of Object.entries(params)) {
        scheduleParam(eng, t - 0.012, k2, v);
      }
      scheduleNote(eng, t, note, true, vel);
      scheduleNote(eng, t + dur, note, false, 0);
    }
  }
}

generateSparse('pluck_lo', SEED ^ 0x11, SCALES.low,
  { GEOMETRY: 0.25, BRIGHTNESS: 0.64, DAMPING: 0.38, POSITION: 0.40, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.48 },
  (r) => ({
    GEOMETRY: 0.14 + r() * 0.42,
    BRIGHTNESS: 0.48 + r() * 0.38,
    DAMPING: 0.28 + r() * 0.28,
    POSITION: 0.18 + r() * 0.66,
    STRIKE_META: r() < 0.82 ? 0.28 + r() * 0.16 : 0.62 + r() * 0.14,
    STRIKE_TIMBRE: 0.38 + r() * 0.30,
  }), [0.10, 0.42]);

generateSparse('pluck_hi', SEED ^ 0x22, SCALES.high,
  { GEOMETRY: 0.30, BRIGHTNESS: 0.72, DAMPING: 0.42, POSITION: 0.48, STRIKE_META: 0.38, STRIKE_TIMBRE: 0.54 },
  (r) => ({
    GEOMETRY: 0.18 + r() * 0.42,
    BRIGHTNESS: 0.55 + r() * 0.35,
    DAMPING: 0.30 + r() * 0.28,
    POSITION: 0.22 + r() * 0.60,
    STRIKE_META: r() < 0.75 ? 0.28 + r() * 0.16 : 0.60 + r() * 0.16,
    STRIKE_TIMBRE: 0.42 + r() * 0.30,
  }), [0.08, 0.30]);

generateSparse('string_pluck', SEED ^ 0x33, SCALES.string,
  { GEOMETRY: 0.15, BRIGHTNESS: 0.70, DAMPING: 0.44, POSITION: 0.40 },
  (r) => ({
    GEOMETRY: 0.04 + r() * 0.30,
    BRIGHTNESS: 0.58 + r() * 0.28,
    DAMPING: 0.34 + r() * 0.22,
    POSITION: 0.26 + r() * 0.46,
  }), [0.12, 0.55]);

generateSparse('grains', SEED ^ 0x44, SCALES.grains,
  { GEOMETRY: 0.50, BRIGHTNESS: 0.76, DAMPING: 0.46, POSITION: 0.50 },
  (r) => ({
    GEOMETRY: 0.32 + r() * 0.40,
    BRIGHTNESS: 0.58 + r() * 0.32,
    DAMPING: 0.34 + r() * 0.26,
    POSITION: 0.28 + r() * 0.48,
  }), [0.25, 0.85]);

// Stage-selected knob changes via real VIBE_EV_STAGE pointer clicks
const stageSel = [
  [0.4, 715, 330],    // GEOMETRY
  [15.05, 835, 255],  // BRIGHTNESS
  [30.05, 830, 455],  // SPACE -> freeze
  [45.05, 650, 455],  // DAMPING
  [53.0, 715, 330],   // GEOMETRY
];
for (const [t, x, y] of stageSel) scheduleStageClick(t, x, y);

for (const [name, list] of events.entries()) {
  list.sort((a, b) => a.t - b.t);
  events.set(name, list);
}
stageEvents.sort((a, b) => a.t - b.t);

// ---- render -------------------------------------------------------------------------------------------------
const stemBase = (gain) => ({
  gain, sumSq: 0, peak: 0,
  secSumSq: new Float64Array(4), secCount: new Uint32Array(4), secPeak: new Float32Array(4),
});
const stems = {
  stage:        stemBase(1.00),
  wind_low:     stemBase(0.44),
  wind_high:    stemBase(0.42),
  feedback:     stemBase(1.00),
  deep:         stemBase(1.15),
  pluck_lo:     stemBase(1.15),
  pluck_hi:     stemBase(1.20),
  string_pluck: stemBase(1.10),
  grains:       stemBase(1.00),
};

const totalFrames = Math.round(DURATION * SR);
const mixL = new Float32Array(totalFrames);
const mixR = new Float32Array(totalFrames);

const stageMp4 = `${OUT_DIR}/resonant_body_ambient_stage.mp4`;
const ff = spawn('ffmpeg', [
  '-y', '-hide_banner', '-loglevel', 'error',
  '-f', 'rawvideo', '-pix_fmt', 'rgb565le', '-s', '960x540', '-r', String(FPS), '-i', '-',
  '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '18', '-pix_fmt', 'yuv420p',
  '-movflags', '+faststart', stageMp4,
], { stdio: ['pipe', 'inherit', 'inherit'] });

const nBlocks = Math.ceil(totalFrames / BLOCK);
const evIdx = {};
for (const name of Object.keys(engines)) evIdx[name] = 0;
let stageClickIdx = 0;
let nextFrame = 0;

function processEvents(name, t) {
  const list = events.get(name) || [];
  let i = evIdx[name];
  while (i < list.length && list[i].t <= t) {
    list[i].fn();
    i++;
  }
  evIdx[name] = i;
}
function processStageClicks(t) {
  while (stageClickIdx < stageEvents.length && stageEvents[stageClickIdx].t <= t) {
    const c = stageEvents[stageClickIdx++];
    const val = c.y * 4096 + c.x;
    engines.stage.e.vibe_wasm_event(19, 0, 1, val, 0);
    engines.stage.e.vibe_wasm_event(19, 2, 0, val, 0);
  }
}

for (let b = 0; b < nBlocks; b++) {
  const t = (b * BLOCK) / SR;
  if (b === 0) {
    updateStage(0, true);
    updateWindLow(0, true);
    updateWindHigh(0, true);
    updateFeedback(0, true);
  } else {
    updateStage(t, false);
    updateWindLow(t, false);
    updateWindHigh(t, false);
    updateFeedback(t, false);
  }

  processStageClicks(t);
  for (const name of Object.keys(engines)) processEvents(name, t);

  const si = secAt(t);
  for (const name of Object.keys(engines)) {
    const eng = engines[name];
    const { l, r } = eng.process(BLOCK);
    const g = stems[name].gain;
    const st = stems[name];
    const base = b * BLOCK;
    const count = Math.min(BLOCK, totalFrames - base);
    for (let i = 0; i < count; i++) {
      const lv = l[i], rv = r[i];
      if (!Number.isFinite(lv) || !Number.isFinite(rv)) continue;
      const raw = (lv + rv) * 0.5;
      const m = raw * g;
      mixL[base + i] += lv * g;
      mixR[base + i] += rv * g;
      st.sumSq += m * m;
      const a = Math.abs(m);
      if (a > st.peak) st.peak = a;
      st.secSumSq[si] += raw * raw;
      st.secCount[si]++;
      const ar = Math.abs(raw);
      if (ar > st.secPeak[si]) st.secPeak[si] = ar;
    }
  }

  let tEnd = ((b + 1) * BLOCK) / SR;
  while (nextFrame < NFRAMES && nextFrame / FPS <= tEnd + 1e-9) {
    const buf = engines.stage.stageDraw();
    ff.stdin.write(Buffer.from(buf));
    nextFrame++;
  }
}
while (nextFrame < NFRAMES) {
  const buf = engines.stage.stageDraw();
  ff.stdin.write(Buffer.from(buf));
  nextFrame++;
}

ff.stdin.end();
await new Promise((resolve, reject) => {
  ff.on('close', (code) => code === 0 ? resolve() : reject(new Error('ffmpeg stage failed ' + code)));
});

// Master fade-out over the last 4 seconds
const fadeStart = DURATION - 4.0;
for (let i = 0; i < totalFrames; i++) {
  const t = i / SR;
  if (t > fadeStart) {
    const u = Math.min(1, (t - fadeStart) / (DURATION - fadeStart));
    const g = 0.5 + 0.5 * Math.cos(Math.PI * u);
    mixL[i] *= g;
    mixR[i] *= g;
  }
}

// Master drive into a 5 ms lookahead peak limiter (0.5 ms attack / 150 ms release), then normalize to -1 dB
{
  const drive = 1.75;
  for (let i = 0; i < totalFrames; i++) {
    mixL[i] *= drive;
    mixR[i] *= drive;
  }
  const threshold = 0.80;
  const look = Math.round(SR * 0.005);
  const p = new Float32Array(totalFrames);
  for (let i = 0; i < totalFrames; i++) p[i] = Math.max(Math.abs(mixL[i]), Math.abs(mixR[i]));
  const env = new Float32Array(totalFrames);
  const dq = new Int32Array(totalFrames);
  let head = 0, tail = 0;
  for (let i = totalFrames - 1; i >= 0; i--) {
    while (head < tail && dq[head] > i + look) head++;
    while (head < tail && p[dq[tail - 1]] <= p[i]) tail--;
    dq[tail++] = i;
    env[i] = p[dq[head]];
  }
  const att = Math.exp(-1 / (SR * 0.0005));
  const rel = Math.exp(-1 / (SR * 0.150));
  let g = 1;
  for (let i = 0; i < totalFrames; i++) {
    const target = env[i] > threshold ? threshold / env[i] : 1;
    g = target < g ? target + (g - target) * att : target + (g - target) * rel;
    mixL[i] *= g;
    mixR[i] *= g;
  }
}

let peak = 0, sumSq = 0;
for (let i = 0; i < totalFrames; i++) {
  const a = Math.abs(mixL[i]), b = Math.abs(mixR[i]);
  if (a > peak) peak = a;
  if (b > peak) peak = b;
  sumSq += mixL[i] * mixL[i] + mixR[i] * mixR[i];
}
const targetPeak = 0.89;
const norm = peak > 0 ? targetPeak / peak : 1.0;
const rms = Math.sqrt(sumSq / (2 * totalFrames)) * norm;

const wavPath = `${OUT_DIR}/resonant_body_ambient.wav`;
{
  const n = totalFrames;
  const buf = Buffer.alloc(44 + n * 4);
  buf.write('RIFF', 0); buf.writeUInt32LE(36 + n * 4, 4);
  buf.write('WAVEfmt ', 8); buf.writeUInt32LE(16, 16);
  buf.writeUInt16LE(1, 20); buf.writeUInt16LE(2, 22);
  buf.writeUInt32LE(SR, 24); buf.writeUInt32LE(SR * 4, 28);
  buf.writeUInt16LE(4, 32); buf.writeUInt16LE(16, 34);
  buf.write('data', 36); buf.writeUInt32LE(n * 4, 40);
  for (let i = 0; i < n; i++) {
    const l = Math.max(-1, Math.min(1, mixL[i] * norm));
    const r = Math.max(-1, Math.min(1, mixR[i] * norm));
    buf.writeInt16LE(Math.round(l * 32767), 44 + i * 4);
    buf.writeInt16LE(Math.round(r * 32767), 46 + i * 4);
  }
  fs.writeFileSync(wavPath, buf);
}

const meta = {
  title: 'Resonant Body — Generative Ambient',
  seed: SEED,
  duration: DURATION, frames: NFRAMES, fps: FPS,
  sections: SECTIONS,
  stems: Object.fromEntries(Object.entries(stems).map(([k, v]) => [k, {
    gain: v.gain, peak: +v.peak.toFixed(4),
    rms: +Math.sqrt(v.sumSq / totalFrames).toFixed(4),
    secRms: Array.from(v.secSumSq, (s, i) => +(Math.sqrt(s / Math.max(1, v.secCount[i]))).toFixed(4)),
    secPeak: Array.from(v.secPeak, (p) => +p.toFixed(4)),
  }])),
  mix: { drive: 1.75, peak: +peak.toFixed(4), norm: +norm.toFixed(4), rms: +rms.toFixed(4) },
};
fs.writeFileSync(`${OUT_DIR}/resonant_body_ambient.json`, JSON.stringify(meta, null, 2));
console.log(JSON.stringify(meta, null, 2));
