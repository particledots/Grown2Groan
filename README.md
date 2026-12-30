# Grown to Groan

An original AU instrument for Logic Pro (also built as VST3): a drone machine. An oscillator plays 16 "bytebeat"
equations, joined by white noise, through a resonant MS20-style low-pass filter moved by an LFO. Inspired by the Maneco
Labs Grone Drone Synth. It is not a copy, contains no Maneco code or artwork, and is not affiliated with Maneco Labs. The
module's guide was used only to understand what the controls do.

**It is not confirmed which equations the module uses, so nothing here claims to sound like it.**

The module ends in a granular effect (Clouds with Parasites firmware). That is not rebuilt here: put **Monas Granum HD**
after this plugin in an Audio FX slot.

Status: **version 0.1.0 finished: tested in Logic on both Macs and working (2026-12-30).**

Tested by Bryn on the M4 Mac mini (macOS Tahoe, Logic Pro 11.2.2) and the Intel Mac (macOS 12.7.8, Logic Pro 10.7.8):

| Test | Result on both Macs |
|---|---|
| Loads and drones straight away, with Logic stopped, at a comfortable level | yes |
| All 16 equations, A0, A1, A2, Sample Rate, Cut and Resonance | no clicks or artifacts |
| All 16 presets | all sound good, no issues |
| Sounds on Playing | stops with Logic |
| Keys on | the pitch follows the notes |
| The same 10 seconds bounced twice | the two sound the same |
| Saved, closed and reopened, with an empty region on the track | drones again with the same settings |
| Dropouts at Quality 4x (asked for the Intel Mac) | none heard |

## What to expect in Logic

- It is an instrument: **AU Instruments > particledots > Grown to Groan**, on a Software Instrument track.
- With **Sounds** on **Always** (first load) it drones as soon as it loads, with no notes, and goes on while Logic is
  stopped. **Playing** makes it sound only while Logic plays; **Note held** only while a note is held.
- **When you reopen a project**, Logic may leave a track with no MIDI region asleep until you click it. One-time fix:
  draw an empty region anywhere on that track and save. (Or switch off File > Project Settings > General > "Only load
  plug-ins needed for project playback".)
- **Bouncing** the same settings from the same place gives the same result every time. Everything random is repeatable.
  Every bounce starts from the oscillator's starting point; with **Restart on Play** on, so does pressing Play. A cycle
  loop does not restart it.
- With Keys on, a restart also puts the pitch back to the Sample Rate knob's own (middle C) until the next note.

## The panel

The "gold sections" look of Anamnesis: black, gold hairline frames, gold lines showing how the sound moves, cream knob
caps inside gold range arcs, blue lamps as the only colour (they mean "on" or "chosen"). `Style.h` has the same colours,
fonts and drawing helpers as Anamnesis 0.3.1 (by way of TZULATOR, which added text measuring and dimming); only its name,
the panel size and the title's text, place and letter spacing are this plugin's.

- The panel is 720 x 566 units. **Zoom** (75% to 200%) is saved with the project.
- The pictures are live: the drone's wave (held still when it repeats), the noise, the side chain, the filter's curve as
  it is right now, and the LFO with a dot where it is (the two random shapes show what the LFO has just done).
- A control that does nothing at the moment is dimmed but still works, so it can be set up in advance.
- Double-click a knob for its default; hold Shift while dragging for fine moves.

## The controls

| Control | What it does |
|---|---|
| Up, Down | Choose the equation (1 to 16; after 16 comes 1). The four lamps show 0 to 15 in binary, so equation 8 shows 0111. |
| A0, A1, A2 | The three numbers in the equation, 0 to 255. What each does depends on the equation. |
| Sample Rate | 250 Hz to 32 kHz: how fast the equation's clock runs, so pitch and speed together. |
| Osc Level, Noise Level | How much of each goes into the mix. |
| CV In, Amount | Moves the Sample Rate by up to 3 octaves each way: LFO, Mod wheel, Drift, Noise or Side chain. |
| Keys, Glide | Keys on: notes set the pitch (middle C is the Sample Rate knob's own pitch; the last note stays). Glide up to 2 s. |
| Side Chain Gain | 0 to +24 dB, for the track chosen in Logic's Side Chain menu. |
| Input | What goes into the filter: the Mix, Both (mix and side chain) or the Side chain alone. |
| Cut, Resonance | 20 Hz to 18 kHz, 12 dB per octave. From about 90% Resonance the filter sings by itself. |
| Mod 1 | How far the LFO moves Cut, up to 4 octaves each way. |
| Mod 2, Mod 2 From | A second source for Cut, up to 4 octaves each way: Mod wheel, Keys (100% follows the notes exactly), Drift, Oscillator, Noise or Side chain. |
| LFO Rate, shape | 0.02 to 30 Hz. Ramp up, ramp down, square, triangle, sine, sweep, random levels, random slopes. |
| Sounds, Fade | When it sounds (see above). Fade (5 ms to 20 s) is the fade in and out for Playing and Note held. |
| Restart on Play | Starts from the same point whenever Logic starts playing (live, a 4 ms dip hides the jump). |
| Listen To | Filter (normal), the Mix before the filter, the Oscillator alone or the Noise alone. |
| Volume | Silent to 0 dB. After it comes a safety limiter at -1 dB that cannot be switched off. |
| Quality | 2x, **4x** (first load) or 8x heavy: how much faster than the project the oscillator and filter run inside. |

**Drift** is a slow random wander, a new goal every five seconds. The sound is mono, the same on both sides.

## How the module maps to the plugin

| Module | Plugin |
|---|---|
| Algo up / down, four LEDs | Up, Down, four lamps |
| A0, A1, A2, Pitch (Sample Rate), Osc Level, Noise Level | the same |
| CV IN (the oscillator's pitch) | CV In menu and Amount; Keys for MIDI notes |
| Osc Out, Noise Out, Filter Out | Listen To |
| Filter In | Input, with Logic's side chain |
| Cut, Rez, Mod 1 | Cut, Resonance, Mod 1 |
| MOD 2 jack | Mod 2 and Mod 2 From |
| LFO rate, waveform, rate LED | Rate, the shape menu, the dot in its picture |
| Clouds section | not built: Monas Granum HD goes after the plugin |

The guide gives no ranges, does not list the equations and does not show the "sweep" shape. All of those are this
plugin's own choices (sweep lingers low, then peaks sharply).

## The 16 equations, and where they come from

| No. | Name | Source |
|---|---|---|
| 1 | Hope | O_C "hope", from royal-paw.com, "Bytebeats in C and Python" (2012) |
| 2 | Love | O_C "love", by stephth, via a YouTube video named in the code |
| 3 | Life | O_C "life", the second one listed at xifeng.weebly.com/bytebeats.html |
| 4 | Tichy | O_C "Tichy", no credit given there |
| 5 to 16 | Slab, Swarm, Choir, Engine, Throat, Gears, Drift, Ladder, Signal, Whistlers, Glass, Rust | original, written for this plugin |

O_C is the Ornament & Crime firmware (github.com/mxmxmx/O_C, `peaks_bytebeat.cpp`, by Tim Churches, based on Olivier
Gillet's work), MIT licence; the notice is kept in `engine/include/groan/Equations.h`. Its other twelve equations are not
used: it credits eleven to Equation Composer, whose own code is under the GPL, and the twelfth to BitWiz, by way of
Equation Composer.

The four from O_C are repaired: as published, some knobs do nothing over much of their travel (Tichy ignores all three).
O_C sets its clock in coarse steps and has a separate pitch multiplier that not every equation uses; here one smooth clock
drives them all, so every equation follows Sample Rate and Keys exactly. The original twelve keep running counters, so
their knobs bend the sound instead of making it jump.

## Presets

Init and one preset for each equation, in the same order: First Light, Lantern Street, Low Tide, Night Signals, Dark Slab,
Swarm at Dusk, Stone Choir, Engine Room, Throat Song, Slow Gears, Drifting Hull, Nowhere Ladder, Lost Signal, Whistlers,
Glass Weather, Rust. They are level matched. A preset never changes Quality, Sounds or Restart on Play.

## How it is built and checked

Every push runs the **Build Grown to Groan** workflow (GitHub Actions). Nothing is compiled on a Mac at home.

1. **Engine self-test** (Linux): no equation falls silent and every knob changes the sound, from the start to hours in;
   pitch; no clicks from any control; the filter's slope, tuning and loudness; the LFO; routing; Sounds, Fade, Restart;
   51 bounces identical whatever came before and whatever the buffer size; heavy random settings never pass the limiter's
   ceiling; the presets' loudness. **The build fails above 8% (2x), 12% (4x) or 22% (8x) of one core.**
2. **Plugin-layer check** (`GroanCheck`, Linux, no host): the control list against `check/golden/layout-0.1.0.txt`, saved
   projects, presets, transport, MIDI, side chain, the panel at every zoom, drawing cost, heavy automation. The run uploads
   **panel-pictures**.
3. **macOS build**: AU and VST3, universal (Apple Silicon and Intel), macOS 11 or newer, ad-hoc signed; Apple's **auval**
   and **pluginval** (strictness 5). Either one failing makes the build red. Then the package with the shared installer
   (checked byte-identical) and INSTALL.txt.

## Reused code (all from particledots repos, apart from the four O_C equations)

- From **TZULATOR**: the repo layout, workflow, check program, panel drawing method and controls, the side chain, the
  down-filter and the installer.
- From **Anamnesis** (through TZULATOR): `Style.h`.
- **New**: equations 5 to 16, the oscillator, the filter (`Filter.h`), the LFO and Drift (`Lfo.h`), the limiter
  (`Limiter.h`), the engine, the presets and the panel layout. The three named files are header-only, so a later plugin can use
  them on their own.

## Installing

Unzip the package and double-click `Install-Unofficial-Plugin.command` (it asks for your Mac password once and installs the
AU). `INSTALL.txt` in the package has the manual steps too.

## Notes

- Fixed identifiers (never to be changed): name Grown to Groan, bundle id `com.particledots.growntogroan`, manufacturer code
  `Pdot`, plugin code `Grwn`, AU type instrument (`aumu`).
- The 26 controls are fixed from 0.1.0; new ones can only be added at the end.

## Plan

1. **Milestone 1 (0.1.0)**: everything above. **Finished** (tested 2026-12-30). No further milestone is planned.

## Later (ideas, not built unless asked)

- LFO in time with Logic's tempo.
- Separate outputs for the oscillator, the noise and the filter.
- Pitch Snap, Scale and Key for the notes.
