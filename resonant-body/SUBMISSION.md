# VIBE Box Challenge submission

- **Name:** RESONANT BODY
- **Version:** 1.5
- **One-line description:** Physical-modeling modal and string synthesizer for
  VIBE FM, ported from the Mutable Instruments Elements DSP engine.
- **License:** MIT (OSI-approved)
- **Repository:** https://github.com/holasoysoler/resonant-body
- **Release:** https://github.com/holasoysoler/resonant-body/releases/tag/v1.5
  (`resonant-body.wasm`, `resonant-body.zip`, `SHA256SUMS`, `stage.png`,
  `editor.png`)
- **Device:** VIBE FM
- **Challenge:** VIBE Box Challenge

## VIBE features used (things the FM-1 cannot do)

1. **Stereo audio inputs IN 1 / IN 2** — external excitation audio drives the
   strike / blow exciters.
2. **480x320 colour display with touch** — organic device UI, pages, meters,
   living resonant-body visualiser and touch selection.
3. **16 velocity pads** — play notes C3-D#4 and mirror state in the on-screen
   4x4 pad map.
4. **Four encoders + A/B + DATA** — four contextual values per page, volume,
   selected knob and FOCUS navigation.
5. **960x540 performance stage** — larger draggable organic control map with
   model badge, play orb and live body visualiser.
6. **DAW-automatable parameters / Editor** — 23 parameters in four groups;
   MODEL is a 3-way choice.
7. **Extra memory** — ~180 KiB DSP state plus stage framebuffer in a
   383 KB wasm, with no heap and no bundled samples.

## Rights and attribution

- Firmware code, UI, icon, firmware renders and demo audio created for this
  entry. `screenshots/stage.png` and `screenshots/editor.png` are captures of
  the firmware running in the VIBE FM web player; host UI/branding belongs to
  its authors and is used only as documentation.
- DSP, lookup tables and stmlib helpers are derived from Mutable Instruments
  Elements / stmlib by Emilie Gillet under the MIT License; attribution and
  full MIT notice are in `LICENSE` and source headers.
- No Elements embedded hit/noise samples or generator scripts are included.
- No Mutable Instruments hardware artwork, name or logo is used; the
  "Elements" name appears only to credit the original engine.

## Rules checklist (VIBE Box Challenge)

- [x] Built with the VIBE FM SDK (Apache-2.0).
- [x] Runs in the VIBE FM Playground/web player without crashing.
- [ ] Desktop VST smoke test not run locally (no DAW access); same `.wasm`
      validated via web player, Editor view, `vibe-check` and `wasmtest`.
- [x] Uses several FM-1-impossible features (audio inputs, 480x320 touch
      screen, pads, four knobs, stage, DAW params/Editor, extra memory).
- [x] Respects the original MIT license and credits Emilie Gillet; extra VIBE
      features added.
- [x] Source published under an OSI-approved license (MIT) when repo is
      pushed by the submission deadline.
- [x] No malware, hateful, illegal, unlicensed samples, code or artwork.
- [x] Public GitHub repository pushed:
      https://github.com/holasoysoler/resonant-body
- [x] GitHub release `v1.5` published:
      https://github.com/holasoysoler/resonant-body/releases/tag/v1.5
- [ ] Submit via https://thefirmwarehub.com/submit/?device=vibe — choose
      VIBE FM, tick "Enter it in the VIBE Box Challenge", fill name,
      description, repo, release, features.

## Submission deadline

**27 December 2026, 23:59 CET**
