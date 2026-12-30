# Changelog

## 0.1.0 — milestone 1 (finished, 2026-12-30)

Tested in Logic on the M4 Mac mini and the Intel Mac: everything on the test list works on both. It drones at once, no clicks
or artifacts from the knobs or the equation buttons, all presets sound good, Playing stops with Logic, Keys sets the pitch,
repeated bounces sound the same, a reopened project comes back with its settings, and no dropouts were heard at 4x. The
tested build is commit 6e796d8; no code has changed since.

- Drone oscillator with 16 bytebeat equations (4 from O_C, repaired; 12 original), A0, A1, A2 and Sample Rate; Up and Down
  buttons and four binary lamps.
- White noise; an MS20-style resonant low-pass filter with Mod 1 (LFO) and Mod 2 (six sources); an LFO with eight shapes.
- CV In for the oscillator's pitch, MIDI notes (Keys, Glide), Logic's side chain as filter input and modulation source.
- Sounds (Always, Playing, Note held) with Fade; Restart on Play; identical bounces every time.
- Listen To (Filter, Mix, Osc, Noise), Volume, a safety limiter that is always on, Quality 2x / 4x / 8x.
- Init and 16 presets, one per equation, level matched.
- The panel in the gold sections look, 720 x 566 units, Zoom 75 to 200%, live pictures.
- The complete control list (26 controls) is fixed from this version: `check/golden/layout-0.1.0.txt`.
