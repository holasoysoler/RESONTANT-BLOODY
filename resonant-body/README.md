# RESONANT BODY

Physical-modeling modal and string synthesizer for VIBE FM, ported from the
Mutable Instruments Elements DSP engine (MIT, Emilie Gillet).

## What it is

- Elements sound architecture: bow / blow / strike exciters, tube + diffuser,
  modal resonator, single string and 5-string chord models, stereo Space and
  the Dattorro/Griesinger plate reverb.
- Procedural exciters replace the original embedded samples: mallet, plectrum,
  particles, flow and noise. No sample data is bundled in the firmware.
- Targets the VIBE FM VST/AU/CLAP plugin, browser Playground and VIBE FM
  hardware from one `.wasm`. Verified in the VIBE FM web player/emulator,
  its Editor view, `vibe-check` and `wasmtest`; the desktop VST wrapper was
  not smoked locally because no DAW was available.
- VIBE-specific features: stereo audio input drives the strike/blow exciters
  (IN 1 = strike, IN 2 = blow), 480x320 colour display with resonator
  visualisation, 16 pads, a 960x540 performance stage and DAW-automatable
  parameters with an Editor layout.
- UI is an organic take on the Elements control set (not a straight panel
  copy): deep forest background with flowing topographic contours, drifting
  spores and a living resonant-body visualiser whose rings and filaments
  react to the model, geometry, brightness and playing activity.
- Knobs are organic layered discs with curved value arcs, cilia ticks and
  glowing halos when selected; colour families: rose BLOW/FLOW, jade STRIKE/
  MALLET, amber resonator, sky SPACE, bone utility controls.
- The stage (plugin/browser) draws the main organic control map around the
  living body; every knob is directly draggable, the PLAY orb latches, the
  model badge cycles MODAL/STRING/STRINGS, and the wheel turns the selected
  knob. The remaining five controls (Mod Rate, Mod Offset, Rev Diff, Rev LP,
  Volume) live on the SPACE/MORE device pages and in the DAW Editor.
- Device screen follows the VIBE FM physical layout: K1-K6 select the six
  sections (SOUND, ENV, TIMBRE, SPACE, TUNE, MORE), encoders 1-4 are the four
  values shown in four columns above F1-F6, F1-F6 are MODEL, HOLD/RELEASE,
  STOP, RESET page, PREV and NEXT, and the 4x4 pad map mirrors pads 1-16.
- Encoder A is volume, encoder B turns the selected knob. Touch selects tabs,
  knobs and the 4x4 on-screen pads (FOCUS + touch enabled); header/play orb
  toggles HOLD and tapping the model name cycles it. HOME/MENU show the
  overview; RETURN always returns to SOUND.

## Controls

| Control | Action |
|---|---|
| Keys / MIDI | Play the monophonic voice (velocity = strength) |
| Encoders 1-4 | The four values shown on the current page (four columns) |
| Encoder A / B | Volume / selected knob |
| Touch | Tap K tabs, knob columns or on-screen pads; tap header/orb to HOLD; tap model to cycle |
| F1 / F2 / F3 | Cycle model / HOLD-RELEASE / STOP all notes |
| F4 / F5 / F6 | RESET current page / PREV page / NEXT page |
| K1-K6 | Pages: SOUND, ENV, TIMBRE, SPACE, TUNE, MORE |
| MENU / LEFT / RIGHT | Control overview / previous page / next page |
| PLAY / STOP | Arm or release HOLD latch / release all notes |
| Pads 1-16 | Play notes C3-D#4; mirrored in the on-screen 4x4 pad map |
| Stage | Main organic control map; drag knobs, click play orb / model badge, wheel selected knob |
| IN 1 / IN 2 | External excitation audio: IN 1 strike, IN 2 blow |
| HOME | Control overview; HOME again or RETURN closes |
| RETURN | Back to the SOUND page |

Pages: SOUND (geometry, brightness, damping, position), ENV (contour,
bow/blow/strike levels), TIMBRE (flow, bow/blow/strike timbres), SPACE (space,
modulation rate/offset, reverb diffusion), TUNE (coarse, fine, FM), MORE
(mallet, reverb LP, volume, model).
MENU and HOME open the control overview; HOME/RETURN closes it. Encoder A is
volume, encoder B is the selected knob.

## Build

Requires Zig 0.13.0 and the VIBE FM SDK (Apache-2.0). From a fresh clone:

```sh
git clone https://github.com/Vibe-FM-SDK/vibe-fm-sdk.git
cd vibe-fm-sdk
ZIG=/path/to/zig sh tools/build.sh ../resonant-body
node tools/vibe-check.mjs build/resonant-body.wasm --manifest ../resonant-body/firmware.json
```

The ready-to-install artifacts are in `release/`:
`resonant-body.wasm`, `resonant-body.zip` and `SHA256SUMS`.

The source in this folder:

- `main.c` — VIBE FM layer: two flows, params, UI, inputs, resampler.
- `elements.c` / `elements.h` — C port of the Elements DSP (32 kHz, 16-frame
  blocks).
- `stmlib_c.h` — C port of the small stmlib subset used by Elements.
- `resources.c` / `resources.h` — MIT-licensed Elements/stmlib lookup tables.

## Screenshots and demo

- `screenshots/stage.png` — stage in the VIBE FM web player
- `screenshots/sound.png`, `env.png`, `timbre.png`, `space.png`, `tune.png`,
  `more.png` — the six device pages
- `screenshots/editor.png` — Editor view with all 23 parameters and groups
- `demo/demo.wav` — rendered demo from the firmware
- `demo/resonant_body_ambient_vhs.mp4` — **latest demo video** (60 s, 1280×720,
  H.264/AAC): ambient render with VHS treatment
- `demo/resonant_body_autopilot.mp4` — song/autopilot render (56 s,
  1280×720, H.264/AAC)

### Demo video

[![RESONANT BODY — ambient VHS demo (60 s)](screenshots/stage.png)](demo/resonant_body_ambient_vhs.mp4)

[▶ Play `resonant_body_ambient_vhs.mp4`](demo/resonant_body_ambient_vhs.mp4) — 60 s, 1280×720, H.264/AAC,
ambient render with VHS treatment.

Also: [▶ `resonant_body_autopilot.mp4`](demo/resonant_body_autopilot.mp4) — 56 s, 1280×720,
song/autopilot render of the stage and score.

## Release

Current release: **v1.5**. See `RELEASE_NOTES.md` and `release/SHA256SUMS`.
The release folder is ready for a GitHub Release (upload both the `.wasm`
and `.zip`; the zip drops onto the VIBE FM VST window).

## Verification

- `vibe-check` v1.5 passes (format, two flows, HOME, touch, buttons by
  `e->down`, 60 s random events, no NaN/Inf, no storage/log in audio,
  constant memory, startup block budget, stage 4.9 ms max).
- `wasmtest` at 44.1 / 48 / 96 kHz: peak 0.768, nan 0, draw ~0.7 ms.
- 21 rate/block combinations (44.1/48/96 kHz × 1,7,16,31,64,128,256) finite
  and bounded; external audio input is bit-identical across block sizes.
- Editor view: 23 parameters, four groups, MODEL choices MODAL/STRING/STRINGS.
- DSP port compared against the original Elements C++ engine: modal and linear
  string paths match within 1-3 LSB; nonlinear string dispersion amplifies
  rounding differences but stays bounded.

## License and attribution

MIT. The DSP, lookup tables and stmlib helpers come from Mutable Instruments
Elements / stmlib (Copyright 2012-2015 Emilie Gillet, MIT). The original
Elements hardware UI, calibration and bootloader are not included; the
embedded hit/noise samples and their generator scripts are not included.
This project is not affiliated with or endorsed by Mutable Instruments; the
"Elements" name is used only to credit the original engine.

`icon.png` and the pure firmware renders are original artwork for this entry.
`demo/demo.wav` is rendered from this firmware. `screenshots/stage.png` and
`screenshots/editor.png` are documentation captures of this firmware running
in the VIBE FM web player; the host UI and VIBE FM branding belong to their
respective authors and are not claimed by this project.
