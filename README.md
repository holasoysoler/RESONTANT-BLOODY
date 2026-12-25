# RESONANT BODY in Blood

Blood (v0.0.22) refactor of **RESONANT BODY**: the physical-modeling modal/string synthesizer ported from the
Mutable Instruments Elements DSP (MIT, Emilie Gillet) and its VIBE FM firmware layer and demo tooling.

Two versions are kept:

- **Current (original) version** — C / Python / JS: saved in `original/` here and pushed as `main` of
  https://github.com/holasoysoler/RESONTANT-BLOODY (`resonant-body/` + `demo/`).
- **Blood version** — this workspace (`pkg/elements`, `pkg/firmware`, `pkg/demo`), committed on the
  `holasoysoler/elements-in-blood` worktree branch.

```text
original/                 current C/Python/JS version (reference copy)
pkg/elements/             Blood port of elements.c, elements.h, stmlib_c.h, resources.c/h
pkg/firmware/             Blood port of main.c (VIBE FM firmware layer)
pkg/firmware/sdk/         vendored VIBE FM SDK C (Apache-2.0, include/src + LICENSE/NOTICE)
pkg/firmware/bridges.c    thin C ABI adapters for the Blood <-> VIBE SDK boundary
pkg/firmware/state_slot.c one static handle slot (Blood has no module-level mutable state)
pkg/demo/                 Blood port of the demo renderers and video/background builders
```

## Build and verify

```sh
export PATH="$HOME/.blood/bin:$PATH"
blood check
blood test
```

### Firmware (wasm)

```sh
blood build firmware.main --target wasm32-unknown-unknown --emit cdylib -o resonant-body.wasm
```

Validate with the VIBE FM SDK tools (from a `vibe-fm-sdk` checkout):

```sh
node tools/vibe-check.mjs resonant-body.wasm --manifest pkg/firmware/firmware.json
node tools/wasmtest.mjs resonant-body.wasm script.json outdir 48000
```

Observed on this machine:

- `vibe-check` — **PASSED** (format, manifest, HOME, touch, buttons by `e->down`, 20 s random events, no
  NaN/Inf, no storage/log in audio, memory stays the same after init, stage 960×540, draw < 10 ms,
  "sounds the same with and without the stage").
- `wasmtest` vs the original `release/resonant-body.wasm` on a scripted 4 s run (notes, encoder, button,
  stage drag, param change, touch): device PNG and stage PNG **bit-identical**; audio max diff **1 LSB** on
  0.18 % of samples (peak 0.8, rms 0.0645 both); 44.1 / 48 / 96 kHz runs finite with `nan: 0`.
- Blood wasm build is freestanding non-shared memory (no `-matomics`); it exports `vibe_on_flows() = 2`
  to match the firmware contract, so the host must not assume a shared-memory parallel audio flow.

### DSP engine parity

`pkg/elements/elements_tests.blood` drives the same deterministic 300-block scenario as the C reference
harness in `original/resonant-body` and checks aggregate values against C:

- modal scenario: **bit-identical** (max abs diff 0 over 9600 samples);
- string / strings scenarios: max abs diff 6.7e-5 / 3.4e-5 (compiler FP rounding; bounded, no NaN/panic);
- `blood test pkg/elements`: 11 tests pass.

## Porting notes (Blood v0.0.22)

- **No module-level mutable state**: the VIBE host calls `vibe_on_*` exports without a context pointer.
  The firmware keeps its `State` in a `std.hot` box and stores the handle in one C static slot
  (`state_slot.c`), read/written through a bare `extern service`. Every export moves the small state
  struct in/out of the box; large buffers (stage framebuffer, `edit_vals`, elements `Engine`) live on the
  heap (`Vec`/`Box`) so their addresses stay stable for the SDK (FOCUS `vf_value` pointers, `vibe_stage`).
- **Reentrancy**: the SDK's `vf_event` can call `vibe_on_event` synchronously for stand-in keys. The
  Blood `vibe_on_event` evaluates `vf_event` before taking the state box, so the nested call finds the box
  free.
- **C boundary**: `bridges.c` only adapts shapes Blood extern services cannot express directly:
  slice `(ptr, len)` wrappers, `vf_event`'s out-parameter, the SDK's static parameter/group/help tables,
  and a NUL-terminated text draw helper (avoids heap allocation in draw after init). `br_input_at`
  keeps input reads platform-ABI-safe.
- **Native demo ABI**: on x86_64 Blood's `Option<Ptr<T>>` is 16 bytes, so the wasm-shaped exports do not
  match C pointers there. The firmware additionally exports `blood_demo_event/audio/draw/stage` taking
  raw addresses (`u64`); `pkg/demo/demo_bridge.c` forwards the SDK C glue to them via
  `-Dvibe_on_*=fw_cb_*` compile flags (set only in the demo package).
- **Deterministic integer math** uses `@overflow(wrap)` / `wrapping_*` where the C used unsigned wrap
  (RNG, noise, hashing); checked arithmetic stays on elsewhere.

## License and attribution

MIT. Elements DSP, lookup tables and stmlib helpers: Copyright 2012-2015 Emilie Gillet (MIT). VIBE FM SDK:
Apache-2.0 (see `pkg/firmware/sdk/LICENSE`, `NOTICE`). Not affiliated with Mutable Instruments.
