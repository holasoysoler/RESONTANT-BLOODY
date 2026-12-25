# RESONANT BODY v1.5

Physical-modeling modal and string synthesizer for VIBE FM, ported from the
Mutable Instruments Elements DSP engine (MIT, Emilie Gillet).

## Highlights

- Elements sound engine in plain C: bow / blow / strike exciters, tube +
  diffuser, 64-mode modal resonator, single-string and 5-string models,
  stereo Space and Dattorro/Griesinger plate reverb.
- Procedural exciters (mallet, plectrum, particles, flow, noise): no embedded
  sample data and no bundled media.
- VIBE-specific playability:
  - stereo audio inputs IN 1 / IN 2 drive strike / blow excitation
  - 480x320 organic UI with living resonant-body visualiser and forest
    contour/spore background
  - 16 velocity pads playing C3-D#4, mirrored in an on-screen 4x4 pad map
  - four encoder columns with context pages on K1-K6
  - F1-F6 soft keys: MODEL, HOLD/RELEASE, STOP, RESET page, PREV, NEXT
  - FOCUS + touch (tabs, knobs, pads, play orb, model badge)
  - 960x540 performance stage: draggable organic control map, play orb,
    model badge, living body visualiser
  - 23 DAW-automatable parameters in 4 Editor groups (EXCITER, RESONATOR,
    SPACE, OUTPUT)
- Two-flow audio architecture (`VIBE_PARALLEL_AUDIO`), 32 kHz internal engine
  with a 16-frame chunker and a 32-frame output lookahead for rate/block-safe
  external input.

## Controls

| Control | Action |
|---|---|
| Keys / MIDI | Play the monophonic voice (velocity = strength) |
| Pads 1-16 | Play notes C3-D#4; mirrored on screen |
| Encoders 1-4 | The four values shown on the current page |
| Encoder A / B | Volume / selected knob |
| F1 / F2 / F3 | Cycle model / HOLD-RELEASE / STOP |
| F4 / F5 / F6 | RESET page / PREV page / NEXT page |
| K1-K6 | SOUND, ENV, TIMBRE, SPACE, TUNE, MORE |
| MENU / LEFT / RIGHT | Control overview / previous page / next page |
| PLAY / STOP | Arm or release HOLD latch / release all notes |
| Touch | Tabs, knobs, on-screen pads, header/orb HOLD, model cycle |
| Stage | Drag knobs, click play orb / model badge, wheel selected knob |
| IN 1 / IN 2 | External excitation audio: IN 1 strike, IN 2 blow |
| HOME / RETURN | Controls overview / back to SOUND |

Pages: SOUND (geometry, brightness, damping, position), ENV (contour,
bow/blow/strike levels), TIMBRE (flow, bow/blow/strike timbres), SPACE (space,
modulation rate/offset, reverb diffusion), TUNE (coarse, fine, FM), MORE
(mallet, reverb LP, volume, model).

## Release contents

- `release/resonant-body.wasm` — firmware for Playground/hardware
- `release/resonant-body.zip` — drop onto the VIBE FM VST window
- `release/SHA256SUMS`
- `icon.png`, `firmware.json`, `README.md`, `LICENSE`, source, screenshots

## Verification

- `vibe-check` **PASSED** (v1.5, 383 KB wasm): two flows, HOME, touch tabs
  6/8, six encoder rings, buttons by `e->down`, 60 s random events without
  crash/NaN, no storage/logging in audio, constant memory, startup budget 8%,
  stage longest frame 4.9 ms, stage sound identical.
- `wasmtest` 44.1 / 48 / 96 kHz: peak 0.768, RMS 0.0508, nan 0, draw mean
  ~0.7 ms (max 1.6 ms).
- 21 rate/block combinations (44.1/48/96 kHz × 1,7,16,31,64,128,256) finite
  and bounded. External IN1/IN2 output is bit-identical across all block
  sizes at all three rates.
- Editor view: 23 parameters, 4 groups, MODEL segmented control with
  MODAL / STRING / STRINGS; parameter metadata checked (0 errors).
- DSP port compared against the original Elements C++ engine: modal and
  linear string paths match within 1-3 LSB; nonlinear dispersion stays
  bounded; fuzz + panic/NaN recovery tested.

## Known limitations

- Stage wheel events in the SDK carry only step counts (no pointer
  coordinates), so the wheel adjusts the selected knob rather than the knob
  under the cursor.
- The stage shows the 17 main controls; the remaining five (Mod Rate,
  Mod Offset, Rev Diff, Rev LP, Volume) are on the device SPACE/MORE pages and
  in the DAW Editor.
- The desktop VST wrapper could not be smoke-tested locally (no DAW
  available). The web player, Editor view, `vibe-check` and `wasmtest` all
  pass; the plugin uses the same `.wasm`.
- Elements freeze mode (`SPACE >= 1.75`) intentionally keeps the reverb tail
  after STOP.

## License and attribution

MIT. Portions derived from Mutable Instruments Elements and stmlib,
Copyright 2012-2015 Emilie Gillet, MIT licensed. The original Elements
hardware UI, calibration, bootloader, embedded samples and sample generator
scripts are not included. This project is not affiliated with or endorsed by
Mutable Instruments; the "Elements" name is used only to credit the original
engine.
