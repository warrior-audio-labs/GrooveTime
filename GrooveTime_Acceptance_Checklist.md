# Groove Time — Acceptance Checklist (owner ear tests)

Restart Rack after install. Test with a drum module or a
sequencer on each clock output.

## Clock
- [ ] Three outputs pulse at their selected rates (16th, 8th,
      32nd, 32nd triplet, 16th triplet, 8th triplet) from the
      same BPM; 32nd is twice the 16th rate; triplet rates sit
      between their straight neighbours as expected.
- [ ] Run button starts/stops all clock outputs and Run Output
      together; Run Input toggles the same way; Run state
      survives patch save/reload.
- [ ] Reset restarts the bar phase from the downbeat.
- [ ] BPM knob changes tempo live; BPM spoken value in BPM.

## External clock
- [ ] Patch a clock into Clock In: outputs follow that tempo
      (BPM display speaks the measured tempo); unplug: back to
      the knob tempo.

## Groove
- [ ] Swing 0% or Groove Amount 0%: perfectly straight 16ths.
- [ ] MPC Swing at high Swing: even 16ths audibly late
      (swing/shuffle feel), and the offset scales with BPM
      (same musical feel at 90 and 140 BPM).
- [ ] Per-output amounts differ: one output straight at 0%,
      another fully grooved at 100% simultaneously.
- [ ] Several groove types from the menu (Boom-Bap, Garage,
      Reggae, Cumbia, Jungle) have distinct, plausible feels;
      selection survives patch reload.

## Ableton groove import
- [ ] Load a 16th-note .agr from a Live library: the menu shows
      its name, selecting it applies that timing feel; patch
      reload keeps it without the original file present.
- [ ] A malformed .agr is rejected and the previous groove
      keeps playing.
- [ ] Clear Loaded Groove restores the previous template choice.
