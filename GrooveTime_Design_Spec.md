# Groove Time — Design Spec

Owner name/slug: **Groove Time** (`GrooveTime`).
Owner description: supplied by dictation 2026-12-16, corrected
with owner approval; full text in `README.md`. Locked wording must
not be altered beyond approved corrections. Manifest description:
"Accessible BPM clock with three outputs, assignable rates, and groove templates."

A simple accessible clock for RackAccess: an internal free-
running clock with BPM and Swing, three assignable clock
outputs with per-output groove depth, Run/Reset transport, and a
groove-template system (context menu) including import of
Ableton `.agr` groove files.

## Structure (owner decisions 2026-12-16)

- **Clock**: internal BPM source 30–300 (default 120); when a
  clock is patched into Clock In the module follows that tempo
  (measured BPM), exactly like ClockStep's source measurement.
- **Transport**: Run button and Run Input start/stop the clock
  *and* the Run Output together. Reset button restarts phase and
  groove cycle. Run defaults On for new instances (free-running
  nature); each patch carries its own Run state in JSON.
- **Three clock outputs**, each with its own Rate selector:
  16th, 8th, 32nd, 32nd triplet, 16th triplet, 8th triplet
  (PPQ 4, 2, 8, 12, 6, 3). All derive from the same tempo source.
- **Swing knob** (0–100%, default 0): global groove depth,
  scaling the selected groove template.
- **Groove Amount per output** (0–100%, default 100%): further
  scales the swing for that output. Effective depth per output =
  Swing x Groove Amount. 0 either way = straight.
- **Groove Type** in the context menu (append-only list, 26
  entries + custom): MPC Swing, MPC60, MPC3000, Garage 2-Step,
  Triplet Shuffle, Dubstep, Reggae, Cumbia, Boom-Bap, G-Funk,
  Neo-Soul / Lo-Fi, Electro, Chicago House, Deep House, Detroit
  Techno, Acid House, Disco Shuffle, Jungle, Liquid DnB, Trap,
  Grime, Speed Garage, Amapiano, Afrobeat, Phonk, Footwork.
- **Ableton groove import**: context menu "Load Ableton Groove
  (.agr)…" opens a file dialog; the parsed 16-step timing table
  becomes the "Loaded .agr Groove" entry (selectable once
  loaded). "Clear Loaded Groove" removes it. The loaded groove's
  name is spoken in the menu. No Ableton content is bundled.
- **Panel**: compact 12 HP (180 x 380), owner-approved; no
  focused editor needed.

## Groove model

Each groove template is a 16-entry offset table (fractions of one
output step, positive = late). At every output step the pulse is
delayed by `table[step % 16] x swing x grooveAmount x stepInterval`.
Because offsets are fractions of the step, the groove follows the
tempo and each output's own rate automatically (a triplet 32nd
output and a straight 8th output each keep correct spacing).
Values are ear-tunable builder constants (pinned in code; exact
table values reviewed in the build's spot-check phase).

## Ableton .agr parsing (user-supplied files only)

`.agr` is gzip-compressed XML with a `<Groove>` root containing a
MIDI clip. Read via the Rack SDK's libarchive (gzip filter; no new
dependency, all platforms). Extract per `MidiNoteEvent` the
`Time` attribute (position relative to the ideal grid) and the
Groove element's `TimingAmount` (0–100 pre-scale). Grid: 1/16
default in beats; offsets converted to fractions of a step and
stored in the 16-entry custom table. `Velocity`/`VelocityAmount`
are read but unused (clock output has no velocity);
`RandomAmount`/`QuantizationAmount` are not imported (documented).
Malformed files are rejected with a spoken status in the menu and
no state change.

## Legal position (owner-approved approach)

Reading user-supplied files for interoperability is the normal
accepted case; the parser is our own clean-room implementation.
We never bundle Ableton groove files or content, and the module
carries no Ableton branding or implied affiliation. Format support
is described factually as compatibility in the README.

## Accessible translations

- All controls standard VCV widgets with clear specific names and
  real-unit spoken values (BPM, %, rate names, groove names).
- Groove selection lives in the context menu per owner decision;
  every menu choice is a named menu item (RackAccess-readable).
- No mouse-only or hidden gestures; compact panel keeps the tab
  path short (12 HP, 16 widgets).

## Persistence

Module JSON: `running` (bool), `grooveType` (index), `customGroove`
(16 floats + name) when loaded. Strict sanitise on load; unknown
keys ignored. Cross-machine: patches carry everything except the
external .agr file itself (the parsed table is stored in JSON, so
a patch keeps working without the original file).
