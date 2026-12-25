#!/usr/bin/env node
// Renders an original AI-composed song with the real RESONANT BODY firmware (WASM).
// Captures the real Resonant Body stage (960x540 RGB565) at 30 fps and mixes real DSP stems.
import fs from 'fs';
import { spawn } from 'child_process';

const ROOT = '/home/soler/orca/workspaces/REA/Elements';
const WASM = `${ROOT}/resonant-body/release/resonant-body.wasm`;
const OUT_DIR = `${ROOT}/demo`;

const SR = 48000;
const BLOCK = 128;
const FPS = 30;
const BPM = 110;
const BEAT = 60 / BPM;
const BAR = 4 * BEAT;
const BARS = 24;
const MUSIC_END = BARS * BAR;
const DURATION = 56.0;
const NFRAMES = Math.round(DURATION * FPS);

// Resonant Body parameter ids (permanent ids from resonant-body/main.c)
const P = {
  ENV_SHAPE: 0, BOW_LEVEL: 1, BLOW_LEVEL: 2, STRIKE_LEVEL: 3,
  COARSE: 4, FINE: 5, FM: 6,
  BLOW_META: 7, STRIKE_META: 8,
  BOW_TIMBRE: 9, BLOW_TIMBRE: 10, STRIKE_TIMBRE: 11,
  GEOMETRY: 12, BRIGHTNESS: 13, DAMPING: 14, POSITION: 15,
  SPACE: 16, MODEL: 17, MOD_RATE: 18, MOD_OFFSET: 19,
  REVERB_DIFFUSION: 20, REVERB_LP: 21, VOLUME: 22,
};

const CHORDS = {
  Dm: { padNote: 50, padGeom: 0.1, bassRoot: 38, arp: [62, 65, 69, 74] },
  Bb: { padNote: 46, padGeom: 0.8, bassRoot: 34, arp: [58, 62, 65, 70] },
  F:  { padNote: 53, padGeom: 0.8, bassRoot: 41, arp: [57, 60, 65, 69] },
  C:  { padNote: 48, padGeom: 0.8, bassRoot: 36, arp: [55, 60, 64, 67] },
  A:  { padNote: 45, padGeom: 0.2, bassRoot: 33, arp: [57, 60, 64, 69] },
};

const PROGRESSION = [
  'Dm', 'Dm', 'Bb', 'Bb',
  'Dm', 'Dm', 'Bb', 'Bb', 'F', 'F', 'C', 'C',
  'Bb', 'C', 'Dm', 'Dm', 'Bb', 'C', 'F', 'C',
  'Dm', 'Bb', 'F', 'Dm',
];

const LEAD = {
  0:  [[0,69,0.5],[0.5,74,0.5],[1,77,0.5],[1.5,81,0.5],[2,77,0.5],[2.5,74,0.5],[3,69,0.9]],
  1:  [[0,72,0.9],[1,69,0.9],[2,65,0.5],[2.5,69,0.5],[3,74,0.9]],
  2:  [[0,70,0.5],[0.5,74,0.5],[1,77,0.5],[1.5,74,0.5],[2,70,0.9],[3,74,0.9]],
  3:  [[0,65,0.5],[0.5,70,0.5],[1,74,0.5],[1.5,77,0.5],[2,74,0.9],[3,69,0.9]],
  4:  [[0,69,0.75],[0.75,65,0.25],[1,62,0.5],[1.5,65,0.5],[2,69,0.75],[2.75,72,0.25],[3,74,1.0]],
  5:  [[0,72,0.5],[0.5,69,0.5],[1,65,1.0],[2,67,0.5],[2.5,69,1.5]],
  6:  [[0,70,0.75],[0.75,74,0.25],[1,77,0.75],[1.75,74,0.25],[2,72,0.5],[2.5,70,0.5],[3,69,1.0]],
  7:  [[0,67,0.5],[0.5,69,0.5],[1,70,1.0],[2,74,0.5],[2.5,72,1.5]],
  8:  [[0,69,0.75],[0.75,72,0.25],[1,77,0.75],[1.75,76,0.25],[2,74,0.5],[2.5,72,0.5],[3,69,1.0]],
  9:  [[0,72,0.5],[0.5,74,0.5],[1,77,1.0],[2,76,0.5],[2.5,72,1.5]],
  10: [[0,67,0.75],[0.75,72,0.25],[1,76,0.75],[1.75,74,0.25],[2,72,0.5],[2.5,67,0.5],[3,69,1.0]],
  11: [[0,70,0.5],[0.5,69,0.5],[1,67,0.5],[1.5,64,0.5],[2,62,1.0],[3,69,1.0]],
  12: [[0,74,0.75],[0.75,77,0.25],[1,79,0.5],[1.5,74,0.5],[2,70,0.5],[2.5,72,0.5],[3,74,1.0]],
  13: [[0,76,0.75],[0.75,79,0.25],[1,76,0.5],[1.5,72,0.5],[2,74,0.5],[2.5,76,0.5],[3,79,1.0]],
  14: [[0,81,0.75],[0.75,77,0.25],[1,74,0.5],[1.5,77,0.5],[2,81,0.75],[2.75,79,0.25],[3,77,1.0]],
  15: [[0,74,0.5],[0.5,72,0.5],[1,69,0.5],[1.5,74,0.5],[2,77,0.5],[2.5,76,0.5],[3,74,1.0]],
  16: [[0,77,0.75],[0.75,74,0.25],[1,70,0.5],[1.5,74,0.5],[2,77,0.5],[2.5,79,0.5],[3,77,1.0]],
  17: [[0,76,0.75],[0.75,74,0.25],[1,72,0.5],[1.5,76,0.5],[2,79,0.75],[2.75,76,0.25],[3,74,1.0]],
  18: [[0,72,0.75],[0.75,77,0.25],[1,81,0.75],[1.75,79,0.25],[2,77,0.5],[2.5,76,0.5],[3,72,1.0]],
  19: [[0,74,0.5],[0.5,76,0.5],[1,79,0.5],[1.5,76,0.5],[2,74,0.5],[2.5,72,0.5],[3,70,0.5],[3.5,69,0.5]],
  20: [[0,74,1.0],[1,72,0.75],[1.75,69,0.75],[2.5,65,1.5]],
  21: [[0,70,1.0],[1,74,0.75],[1.75,77,0.75],[2.5,74,1.5]],
  22: [[0,72,1.0],[1,77,0.75],[1.75,76,0.75],[2.5,72,1.5]],
  23: [[0,74,0.75],[0.75,69,0.5],[1.5,65,0.5],[2,62,4.5]],
};

const SECTION = (bar) => bar < 4 ? 0 : bar < 12 ? 1 : bar < 20 ? 2 : 3;

function sectionName(bar) {
  return bar < 4 ? 'INTRO' : bar < 12 ? 'VERSE' : bar < 20 ? 'CHORUS' : 'OUTRO';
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
    this.stats = { sumL: 0, sumR: 0, peak: 0 };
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

// ---- smooth automation ----------------------------------------------------------------------------------------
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
      if (force || Math.abs(target - prev) > 0.0008) {
        engine.param(idx, target);
        state.set(idx, target);
      }
    }
  };
}

// ---- event scheduling ---------------------------------------------------------------------------------------
const events = new Map(); // engine name -> array
const stageEvents = [];   // stage selection clicks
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
for (const name of ['lead', 'pad', 'bass', 'arp', 'kick', 'snare', 'hat']) {
  engines[name] = new Engine(name);
}

// ---- base patches -------------------------------------------------------------------------------------------
// Lead / stage engine
engines.lead.setParams({
  BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0, COARSE: 0.0, FINE: 0.0, FM: 0.0,
  BLOW_META: 0.5, BOW_TIMBRE: 0.5, BLOW_TIMBRE: 0.5,
  MOD_RATE: 0.45, MOD_OFFSET: 0.30,
  REVERB_DIFFUSION: 0.62, REVERB_LP: 0.72, VOLUME: 0.9,
});
const leadCurves = {
  ENV_SHAPE: [[0, 0.30], [4 * BAR, 0.24], [12 * BAR, 0.24], [20 * BAR, 0.28], [24 * BAR, 0.30]],
  STRIKE_LEVEL: [[0, 0.68], [2 * BAR, 0.74], [4 * BAR, 0.80], [12 * BAR, 0.84], [16 * BAR, 0.86], [20 * BAR, 0.78], [24 * BAR, 0.70]],
  STRIKE_META: [[0, 0.35], [4 * BAR, 0.32], [12 * BAR, 0.30], [20 * BAR, 0.33], [24 * BAR, 0.35]],
  STRIKE_TIMBRE: [[0, 0.45], [4 * BAR, 0.48], [12 * BAR, 0.50], [20 * BAR, 0.46], [24 * BAR, 0.45]],
  BOW_LEVEL: [[0, 0.0], [DURATION, 0.0]],
  GEOMETRY: [[0, 0.24], [2 * BAR, 0.28], [4 * BAR, 0.30], [8 * BAR, 0.34], [12 * BAR - 0.05, 0.34], [12 * BAR + 0.05, 0.12], [16 * BAR, 0.16], [20 * BAR - 0.05, 0.16], [20 * BAR + 0.05, 0.24], [24 * BAR, 0.24]],
  BRIGHTNESS: [[0, 0.55], [2 * BAR, 0.60], [4 * BAR, 0.68], [8 * BAR, 0.74], [12 * BAR, 0.76], [16 * BAR, 0.80], [20 * BAR, 0.70], [24 * BAR, 0.58]],
  DAMPING: [[0, 0.35], [2 * BAR, 0.36], [4 * BAR, 0.38], [8 * BAR, 0.40], [12 * BAR, 0.36], [16 * BAR, 0.40], [20 * BAR, 0.38], [24 * BAR, 0.34]],
  POSITION: [[0, 0.32], [4 * BAR, 0.38], [12 * BAR, 0.42], [20 * BAR, 0.36], [24 * BAR, 0.30]],
  SPACE: [[0, 0.90], [2 * BAR, 0.95], [4 * BAR, 0.98], [12 * BAR, 1.02], [16 * BAR, 1.08], [20 * BAR, 1.15], [24 * BAR, 1.25], [DURATION, 1.25]],
  VOLUME: [[0, 0.9], [12 * BAR - 0.05, 0.9], [12 * BAR + 0.05, 0.5], [20 * BAR - 0.05, 0.5], [20 * BAR + 0.05, 0.85], [MUSIC_END + 1.0, 0.85]],
};
const updateLead = buildSmooth(engines.lead, leadCurves);

// Pad engine (STRINGS model)
engines.pad.setParams({
  MODEL: 2, ENV_SHAPE: 0.55, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.76, STRIKE_META: 0.34, STRIKE_TIMBRE: 0.42,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  BLOW_META: 0.5, BOW_TIMBRE: 0.5, BLOW_TIMBRE: 0.5,
  BRIGHTNESS: 0.55, DAMPING: 0.54, POSITION: 0.35,
  SPACE: 0.98, MOD_RATE: 0.42, MOD_OFFSET: 0.35,
  REVERB_DIFFUSION: 0.66, REVERB_LP: 0.72, VOLUME: 1.0,
});
const updatePad = buildSmooth(engines.pad, {
  BRIGHTNESS: [[0, 0.48], [4 * BAR, 0.56], [12 * BAR, 0.62], [20 * BAR, 0.66], [24 * BAR, 0.56], [DURATION, 0.50]],
  DAMPING: [[0, 0.50], [4 * BAR, 0.54], [12 * BAR, 0.58], [20 * BAR, 0.58], [23 * BAR, 0.58], [23 * BAR + 0.25, 0.72], [24 * BAR, 0.72], [DURATION, 0.72]],
  SPACE: [[0, 0.90], [4 * BAR, 0.98], [12 * BAR, 1.06], [20 * BAR, 1.14], [24 * BAR, 1.35], [DURATION, 1.35]],
  STRIKE_LEVEL: [[0, 0.62], [4 * BAR, 0.72], [12 * BAR, 0.78], [20 * BAR, 0.74], [24 * BAR, 0.60]],
});

// Bass engine
engines.bass.setParams({
  MODEL: 0, ENV_SHAPE: 0.18, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.90, STRIKE_META: 0.30, STRIKE_TIMBRE: 0.24,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  BLOW_META: 0.5, BOW_TIMBRE: 0.5, BLOW_TIMBRE: 0.5,
  GEOMETRY: 0.12, BRIGHTNESS: 0.35, DAMPING: 0.20, POSITION: 0.22,
  SPACE: 0.16, MOD_RATE: 0.30, MOD_OFFSET: 0.25,
  REVERB_DIFFUSION: 0.45, REVERB_LP: 0.50, VOLUME: 0.40,
});
const updateBass = buildSmooth(engines.bass, {
  BRIGHTNESS: [[0, 0.32], [4 * BAR, 0.36], [12 * BAR, 0.42], [20 * BAR, 0.36], [24 * BAR, 0.32]],
  DAMPING: [[0, 0.18], [4 * BAR, 0.20], [12 * BAR, 0.25], [20 * BAR, 0.21], [24 * BAR, 0.18]],
  SPACE: [[0, 0.10], [4 * BAR, 0.14], [12 * BAR, 0.18], [20 * BAR, 0.14]],
});

// Arp engine (chorus motion)
engines.arp.setParams({
  MODEL: 0, ENV_SHAPE: 0.19, BOW_LEVEL: 0.0, BLOW_LEVEL: 0.0,
  STRIKE_LEVEL: 0.70, STRIKE_META: 0.35, STRIKE_TIMBRE: 0.56,
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  BLOW_META: 0.5, BOW_TIMBRE: 0.5, BLOW_TIMBRE: 0.5,
  GEOMETRY: 0.25, BRIGHTNESS: 0.78, DAMPING: 0.30, POSITION: 0.45,
  SPACE: 0.95, MOD_RATE: 0.4, MOD_OFFSET: 0.3,
  REVERB_DIFFUSION: 0.62, REVERB_LP: 0.72, VOLUME: 1.0,
});

// Percussion engines
const percBase = {
  COARSE: 0.0, FINE: 0.0, FM: 0.0,
  BOW_LEVEL: 0.0, BOW_TIMBRE: 0.5,
  REVERB_DIFFUSION: 0.5, REVERB_LP: 0.6, MOD_RATE: 0.5, MOD_OFFSET: 0.3,
  VOLUME: 1.0,
};
engines.kick.setParams({
  ...percBase, MODEL: 0, ENV_SHAPE: 0.15, STRIKE_LEVEL: 0.95, STRIKE_META: 0.28, STRIKE_TIMBRE: 0.12,
  BLOW_LEVEL: 0.0, BLOW_META: 0.5, BLOW_TIMBRE: 0.5,
  GEOMETRY: 0.05, BRIGHTNESS: 0.28, DAMPING: 0.26, POSITION: 0.25, SPACE: 0.08, VOLUME: 0.40,
});
engines.snare.setParams({
  ...percBase, MODEL: 0, ENV_SHAPE: 0.24, STRIKE_LEVEL: 0.55, STRIKE_META: 0.68, STRIKE_TIMBRE: 0.60,
  BLOW_LEVEL: 0.65, BLOW_META: 0.55, BLOW_TIMBRE: 0.85,
  GEOMETRY: 0.42, BRIGHTNESS: 0.75, DAMPING: 0.12, POSITION: 0.50, SPACE: 0.30, VOLUME: 0.15,
});
engines.hat.setParams({
  ...percBase, MODEL: 0, ENV_SHAPE: 0.12, STRIKE_LEVEL: 0.0, STRIKE_META: 0.70, STRIKE_TIMBRE: 0.90,
  BLOW_LEVEL: 0.90, BLOW_META: 0.50, BLOW_TIMBRE: 0.95,
  GEOMETRY: 0.55, BRIGHTNESS: 0.90, DAMPING: 0.06, POSITION: 0.50, SPACE: 0.30, VOLUME: 0.12,
});

// ---- schedule the score -------------------------------------------------------------------------------------
// Lead melody events
for (let bar = 0; bar < BARS; bar++) {
  const notes = LEAD[bar] || [];
  const sec = SECTION(bar);
  for (const [beat, note, dur] of notes) {
    const t0 = bar * BAR + beat * BEAT + 0.006;
    const t1 = t0 + Math.max(0.08, dur * BEAT * 0.92);
    let vel = sec === 0 ? 0.58 : sec === 1 ? 0.78 : sec === 2 ? 0.84 : 0.72;
    if (Math.abs(beat - Math.round(beat)) < 1e-6) vel += 0.04;
    scheduleNote('lead', t0, note, true, Math.min(1, vel));
    scheduleNote('lead', t1 - 0.006, note, false, 0);
  }
}
// Lead model changes (visible on the real stage badge)
scheduleParam('lead', 12 * BAR - 0.02, 'MODEL', 1);
scheduleParam('lead', 20 * BAR - 0.02, 'MODEL', 0);
scheduleParam('lead', 20 * BAR + 0.02, 'BOW_LEVEL', 0.0);

// Stage-selected knob changes (real VIBE_EV_STAGE pointer clicks)
const stageSel = [
  [0.2, 715, 330],        // GEOMETRY
  [4 * BAR + 0.1, 835, 255],  // BRIGHTNESS
  [8 * BAR + 0.1, 650, 455],  // DAMPING
  [12 * BAR + 0.1, 715, 330], // GEOMETRY (string dispersion)
  [16 * BAR + 0.1, 830, 455], // SPACE
  [20 * BAR + 0.1, 650, 455], // DAMPING
  [23 * BAR + 0.1, 830, 455], // SPACE
];
for (const [t, x, y] of stageSel) scheduleStageClick(t, x, y);

// Pad chords
let segStart = 0;
for (let bar = 0; bar <= BARS; bar++) {
  if (bar === BARS || (bar > 0 && PROGRESSION[bar] !== PROGRESSION[bar - 1])) {
    const name = PROGRESSION[segStart];
    const ch = CHORDS[name];
    const t0 = segStart * BAR + 0.015;
    const isLast = bar === BARS;
    let t1 = bar * BAR - 0.05;
    if (isLast) t1 = MUSIC_END + 1.8;
    scheduleParam('pad', t0 - 0.006, 'GEOMETRY', ch.padGeom);
    scheduleNote('pad', t0, ch.padNote, true, 0.82);
    scheduleNote('pad', t1, ch.padNote, false, 0);
    segStart = bar;
  }
}

// Bass line
for (let bar = 0; bar < BARS; bar++) {
  const ch = CHORDS[PROGRESSION[bar]];
  const root = ch.bassRoot;
  let pattern = [];
  if (bar < 4) pattern = [[0, root, 1.8], [2, root, 1.8]];
  else if (bar < 12) pattern = [
    [0, root, 0.9], [1.5, root, 0.4], [2, root + 7, 0.9], [3, root, 0.4], [3.5, root + 12, 0.4],
  ];
  else if (bar < 20) pattern = [
    [0, root, 0.9], [1, root, 0.4], [1.5, root + 12, 0.4], [2, root, 0.9], [2.75, root + 7, 0.4], [3.5, root + 12, 0.4],
  ];
  else if (bar < 23) pattern = [[0, root, 1.8], [2, root, 1.8]];
  else pattern = [[0, root, 3.5]];
  for (const [beat, note, dur] of pattern) {
    const t0 = bar * BAR + beat * BEAT + 0.006;
    const t1 = t0 + Math.max(0.09, dur * BEAT * 0.9);
    scheduleNote('bass', t0, note, true, 0.88);
    scheduleNote('bass', t1 - 0.006, note, false, 0);
  }
}

// Arp in chorus (bars 12-19)
const arpPattern = [0, 1, 2, 3, 2, 1, 2, 3];
for (let bar = 12; bar < 20; bar++) {
  const ch = CHORDS[PROGRESSION[bar]];
  for (let i = 0; i < 8; i++) {
    const beat = i * 0.5;
    const note = ch.arp[arpPattern[i]];
    const t0 = bar * BAR + beat * BEAT + 0.008;
    const t1 = t0 + 0.42 * BEAT;
    const vel = (i % 2 === 0 ? 0.58 : 0.42);
    scheduleNote('arp', t0, note, true, vel);
    scheduleNote('arp', t1, note, false, 0);
  }
}

// Percussion patterns
function kickBeats(bar) {
  if (bar < 4) return [0, 2];
  if (bar < 12) return bar % 2 === 0 ? [0, 2] : [0, 1.5, 2];
  if (bar < 20) return [0, 1.5, 2, 3.5];
  if (bar < 23) return [0, 2];
  return [0];
}
function snareBeats(bar) {
  if (bar < 4) return [];
  if (bar < 19) return [1, 3];
  if (bar === 19) return [1, 3, 3.25, 3.5, 3.75];
  if (bar < 23) return [1, 3];
  return [];
}
function hatBeats(bar) {
  if (bar < 2) return [[0,0.38],[1,0.30],[2,0.38],[3,0.30]];
  if (bar < 4) return [[0,0.35],[0.5,0.26],[1,0.35],[1.5,0.26],[2,0.35],[2.5,0.26],[3,0.35],[3.5,0.26]];
  if (bar < 12) return [
    [0,0.58],[0.5,0.34],[1,0.48],[1.5,0.34],[2,0.58],[2.5,0.34],[3,0.48],[3.5,0.34],
  ];
  if (bar < 20) {
    const a = [];
    for (let i = 0; i < 16; i++) {
      const beat = i * 0.25;
      const v = i % 4 === 0 ? 0.58 : (i % 2 === 0 ? 0.40 : 0.28);
      a.push([beat, v]);
    }
    return a;
  }
  if (bar < 23) return [
    [0,0.42],[0.5,0.28],[1,0.38],[1.5,0.28],[2,0.42],[2.5,0.28],[3,0.38],[3.5,0.28],
  ];
  return [[0,0.38],[1,0.30],[2,0.34],[3,0.26]];
}
for (let bar = 0; bar < BARS; bar++) {
  for (const beat of kickBeats(bar)) {
    const t0 = bar * BAR + beat * BEAT + 0.004;
    scheduleNote('kick', t0, 28, true, 0.92);
    scheduleNote('kick', t0 + 0.44 * BEAT, 28, false, 0);
  }
  for (const beat of snareBeats(bar)) {
    const t0 = bar * BAR + beat * BEAT + 0.004;
    scheduleNote('snare', t0, 62, true, 0.78);
    scheduleNote('snare', t0 + 0.22 * BEAT, 62, false, 0);
  }
  for (const [beat, vel] of hatBeats(bar)) {
    const t0 = bar * BAR + beat * BEAT + 0.005;
    scheduleNote('hat', t0, 84, true, vel);
    scheduleNote('hat', t0 + 0.12 * BEAT, 84, false, 0);
  }
}

// Sort all events
for (const [name, list] of events.entries()) {
  list.sort((a, b) => a.t - b.t);
  events.set(name, list);
}
stageEvents.sort((a, b) => a.t - b.t);

// ---- render -------------------------------------------------------------------------------------------------
const stemBase = (gain) => ({
  gain, sumSq: 0, peak: 0,
  secSumSq: new Float64Array(5), secCount: new Uint32Array(5), secPeak: new Float32Array(5),
});
const stems = {
  lead:  stemBase(0.72),
  pad:   stemBase(0.75),
  bass:  stemBase(1.00),
  arp:   stemBase(0.70),
  kick:  stemBase(0.80),
  snare: stemBase(0.80),
  hat:   stemBase(0.80),
};
const secRanges = [
  [0, 4 * BAR], [4 * BAR, 12 * BAR], [12 * BAR, 20 * BAR],
  [20 * BAR, 24 * BAR], [24 * BAR, DURATION],
];
const secAt = (t) => {
  for (let i = 0; i < secRanges.length; i++) {
    if (t >= secRanges[i][0] && t < secRanges[i][1]) return i;
  }
  return 4;
};

const totalFrames = Math.round(DURATION * SR);
const mixL = new Float32Array(totalFrames);
const mixR = new Float32Array(totalFrames);

// Start ffmpeg for real stage RGB565 capture (converted to h264)
const stageMp4 = `${OUT_DIR}/resonant_body_stage.mp4`;
const ff = spawn('ffmpeg', [
  '-y', '-hide_banner', '-loglevel', 'error',
  '-f', 'rawvideo', '-pix_fmt', 'rgb565le', '-s', '960x540', '-r', String(FPS), '-i', '-',
  '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '18', '-pix_fmt', 'yuv420p',
  '-movflags', '+faststart', stageMp4,
], { stdio: ['pipe', 'inherit', 'inherit'] });

let ffBackpressure = false;
function writeStageFrame(buf) {
  if (!ff.stdin.write(buf)) ffBackpressure = true;
}

const nBlocks = Math.ceil(totalFrames / BLOCK);
let leadEventIdx = 0;
let stageClickIdx = 0;
const evIdx = {};
for (const name of Object.keys(engines)) evIdx[name] = 0;
let nextFrame = 0;
let lastStageBuf = null;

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
    engines.lead.e.vibe_wasm_event(19, 0, 1, val, 0);
    engines.lead.e.vibe_wasm_event(19, 2, 0, val, 0);
  }
}

for (let b = 0; b < nBlocks; b++) {
  const t = (b * BLOCK) / SR;

  // initial parameter state at t=0
  if (b === 0) {
    updateLead(0, true);
    updatePad(0, true);
    updateBass(0, true);
  } else {
    updateLead(t, false);
    updatePad(t, false);
    updateBass(t, false);
  }
  if (t >= MUSIC_END + 1.0) {
    // fade lead/pad gently after the last chord
    const fade = Math.max(0, 1 - (t - (MUSIC_END + 1.0)) / 2.6);
    engines.lead.param(P.VOLUME, fade);
    engines.pad.param(P.VOLUME, fade);
  }

  processStageClicks(t);
  for (const name of Object.keys(engines)) processEvents(name, t);

  for (const name of Object.keys(engines)) {
    const eng = engines[name];
    const { l, r } = eng.process(BLOCK);
    const g = stems[name].gain;
    const st = stems[name];
    const base = b * BLOCK;
    const count = Math.min(BLOCK, totalFrames - base);
    const si = secAt(t);
    for (let i = 0; i < count; i++) {
      const lv = l[i], rv = r[i];
      if (!Number.isFinite(lv) || !Number.isFinite(rv)) {
        if (!st.bad) { st.bad = 0; st.firstBad = t; }
        st.bad++;
        continue;
      }
      mixL[base + i] += lv * g;
      mixR[base + i] += rv * g;
      const raw = (lv + rv) * 0.5;
      const m = raw * g;
      st.sumSq += m * m;
      const a = Math.abs(m);
      if (a > st.peak) st.peak = a;
      st.secSumSq[si] += raw * raw;
      st.secCount[si]++;
      const ar = Math.abs(raw);
      if (ar > st.secPeak[si]) st.secPeak[si] = ar;
    }
  }

  // Capture real stage frames at FPS
  let tEnd = ((b + 1) * BLOCK) / SR;
  while (nextFrame < NFRAMES && nextFrame / FPS <= tEnd + 1e-9) {
    const buf = engines.lead.stageDraw();
    lastStageBuf = Buffer.from(buf); // copy: the WASM memory is reused by the next draw
    writeStageFrame(lastStageBuf);
    nextFrame++;
  }
}

// Pad out final stage frames if the last block ends slightly before the last frame time
while (nextFrame < NFRAMES) {
  const buf = engines.lead.stageDraw();
  writeStageFrame(Buffer.from(buf));
  nextFrame++;
}

ff.stdin.end();
await new Promise((resolve, reject) => {
  ff.on('close', (code) => code === 0 ? resolve() : reject(new Error('ffmpeg stage failed ' + code)));
});

// Transparent 5 ms lookahead peak limiter (0.5 ms attack / 150 ms release), then normalize to -1 dB
{
  const threshold = 0.80;
  const look = Math.round(SR * 0.005);
  const p = new Float32Array(totalFrames);
  for (let i = 0; i < totalFrames; i++) {
    p[i] = Math.max(Math.abs(mixL[i]), Math.abs(mixR[i]));
  }
  // Sliding maximum over [i, i + look] using a monotonic deque.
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

// Write mixed WAV (normalize to -1 dB)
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

const wavPath = `${OUT_DIR}/resonant_body_song.wav`;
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
  bpm: BPM, beat: BEAT, bar: BAR, bars: BARS,
  musicEnd: MUSIC_END, duration: DURATION, frames: NFRAMES, fps: FPS,
  key: 'D minor', title: 'Resonant Body — Autopilot',
  sections: [
    { name: 'INTRO', start: 0, end: 4 * BAR },
    { name: 'VERSE', start: 4 * BAR, end: 12 * BAR },
    { name: 'CHORUS', start: 12 * BAR, end: 20 * BAR },
    { name: 'OUTRO', start: 20 * BAR, end: 24 * BAR },
    { name: 'TAIL', start: 24 * BAR, end: DURATION },
  ],
  stems: Object.fromEntries(Object.entries(stems).map(([k, v]) => [k, {
    gain: v.gain, peak: +v.peak.toFixed(4),
    rms: +Math.sqrt(v.sumSq / totalFrames).toFixed(4),
    bad: v.bad || 0, firstBad: v.firstBad ?? null,
    secRms: Array.from(v.secSumSq, (s, i) => +(Math.sqrt(s / Math.max(1, v.secCount[i]))).toFixed(4)),
    secPeak: Array.from(v.secPeak, (p) => +p.toFixed(4)),
  }])),
  mix: { peak: +peak.toFixed(4), norm: +norm.toFixed(4), rms: +rms.toFixed(4) },
};
fs.writeFileSync(`${OUT_DIR}/resonant_body_song.json`, JSON.stringify(meta, null, 2));
console.log(JSON.stringify(meta, null, 2));
