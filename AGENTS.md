# RESONANT BODY in Blood

Blood port of RESONANT BODY (Mutable Instruments Elements DSP + VIBE FM firmware layer) and its demo tooling.

- `original/` — the C/Python/JS version kept for reference (also saved at https://github.com/holasoysoler/RESONTANT-BLOODY main).
- `pkg/elements` — Blood port of the Elements DSP engine (port of `elements.c`, `stmlib_c.h`, `resources.c`).
- `pkg/firmware` — Blood port of the VIBE FM firmware layer (`main.c`), linked against the vendored VIBE FM SDK C sources.
- `pkg/demo` — Blood ports of the demo renderers and video/background builders.

Run `blood check`, `blood test` from the workspace root. Build the firmware wasm with `blood build firmware.main --target wasm32-unknown-unknown --emit cdylib -o resonant-body.wasm`.
