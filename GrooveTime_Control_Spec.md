# Groove Time — Control Spec (frozen build contract)

Frozen 2026-12-16 from owner-locked design session. Manifest
version 2.0.0 (Rack ABI major gate) at first build. Owner descriptions
supplied and approved 2026-12-16 (README.md).

## Panel format

Compact panel, **12 HP = 180 px wide x 380 high** (owner-
approved). Creation order = strict (y, x). Knobs/selectors r14;
switches/buttons/jacks r11. No focused editor.

Panel bands (x centers):
- y=30: Run button x45; Reset button x135.
- y=70: BPM x45; Swing x135.
- y=110: Rate 1 x30; Rate 2 x90; Rate 3 x150.
- y=150: Groove Amount 1 x30; Groove Amount 2 x90; Groove Amount 3 x150.
- y=190: Clock In x45; Run In x135.
- y=230: Clock Out 1 x30; Clock Out 2 x90; Clock Out 3 x150.
- y=270: Run Out x90.

## Parameters (10, config order = enum order, append-only forever)

1. RUN_BUTTON_PARAM (VCVButton momentary, "Run" — toggles transport;
   state stored in JSON, default running)
2. RESET_BUTTON_PARAM (VCVButton momentary, "Reset")
3. BPM_KNOB_PARAM (30–300, default 120, snap, "BPM", unit " BPM";
   quantity speaks effective BPM when Clock In follows an external clock)
4. SWING_KNOB_PARAM (0–100%, default 0, "Swing", unit "%")
5. RATE_1_PARAM … 7. RATE_3_PARAM (snap selector, "Clock 1 Rate"…
   values {16th, 8th, 32nd, 32nd triplet, 16th triplet, 8th triplet},
   default 16th)
8. GROOVE_AMOUNT_1_PARAM … 10. GROOVE_AMOUNT_3_PARAM (0–100%,
   default 100, "Clock 1 Groove Amount"…)

## Inputs (2) / Outputs (4)

Inputs: CLOCK_INPUT ("Clock Input"), RUN_INPUT ("Run Input").
Outputs: CLOCK1_OUTPUT, CLOCK2_OUTPUT, CLOCK3_OUTPUT, RUN_OUTPUT.
No lights.

## Engine rules (builder freezes)

- All inputs sanitised (finite-clamped); outputs clamped ±10 V;
  allocation-free audio path.
- **Tempo source**: internal BPM knob when Clock In unpatched.
  When patched: measure edge interval (each incoming edge = one
  beat, ClockStep freeze); BPM = clamp(60 / interval, 30, 300).
  Invalid/stale source falls back to the knob value.
- **Rates** (PPQ): 16th 4, 8th 2, 32nd 8, 32nd triplet 12,
  16th triplet 6, 8th triplet 3. Step interval = (60/BPM)/PPQ.
- **Run**: button press toggles running; Run Input rising edge
  toggles it too; Run Output 10 V while running else 0 V.
  While stopped all clock outputs 0 V. Reset sets all phases to 0.
- **Pulse**: fixed 5 ms trigger, 10 V (ClockStep standard).
- **Groove**: 16-entry table; pulse k is delayed by
  `table[k%16] x swing01 x amount01 x stepInterval` seconds via a
  small delay queue (max 64 pending entries; drop newest if full,
  documented). Positive only (late); values 0..0.5.
- **Groove tables** (fraction of a step at full depth; ear-tunable
  builder constants, pinned in code and reviewed in spot-checks):
  MPC Swing .25 alternating; MPC60 .28; MPC3000 .33; Garage
  2-Step .38/.30 alternating; Triplet Shuffle .333; Dubstep
  .08/.12; Reggae .30/.22; Cumbia .12/.06/.12/.10 (limping 16ths);
  Boom-Bap .38; G-Funk .42; Neo-Soul .40/.34/.36/.30;
  Electro .30; Chicago House .18; Deep House .24; Detroit
  Techno .10; Acid House .20; Disco Shuffle (8th grid) .35 on
  steps 2,6,10,14; Jungle .45/.30/.40/.35; Liquid DnB .15;
  Trap .12/.24; Grime .12; Speed Garage .26; Amapiano
  .28/.18/.24/.20; Afrobeat .20; Phonk .34; Footwork
  .44/.22/.44/.30. Alternating values apply on even/odd steps.
- **Custom .agr groove**: replaces the table when the "Loaded .agr
  Groove" type is selected; does not alter other types.

## Context menu

- Groove Type submenu: 26 named grooves (radio, current marked) +
  "Loaded .agr Groove" (only when one is loaded).
- "Load Ableton Groove (.agr)…" (file dialog; parse failure keeps
  state and speaks an error line as the item label suffix? no —
  failures are shown via Rack dialog, documented).
- "Clear Loaded Groove".
Menu actions are not stored-scene changes (no undo entries;
module data is patch-persisted).

## JSON persistence

`running` (bool, default true), `grooveType` (int 0–26),
`customGroove` ({name: string, offsets: [16 floats]}) when loaded.
Strict sanitise/clamp on load; unknown keys ignored. Runtime state
(phase, pending queue) resets on load.

## Defaults

Running On; BPM 120; Swing 0%; all three rates 16th; all groove
amounts 100%; groove type MPC Swing; no custom groove loaded.
