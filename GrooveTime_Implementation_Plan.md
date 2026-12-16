# Groove Time — Implementation Plan

Phased build with checkpoints between phases (session-resume
from disk: specs + MemoryWrites + git). Build only on owner
go-ahead. Compact 12 HP panel; no focused editor.

## Phase 1 — scaffold, data model, JSON
plugin.json (slug GrooveTime, version 2.0.0, description =
owner-approved manifest line once agreed; long text pending
corrections), Makefile, plugin.cpp/hpp, module skeleton:
10 params / 2 inputs / 4 outputs per Control Spec (append-only
enums from day one), GrooveTable data (26 tables + custom),
JSON round-trip (`running`, `grooveType`, `customGroove`) with
strict sanitising, defaults per spec. Checkpoint: clean compile.

## Phase 2 — clock engine
Internal BPM source; external clock measurement from Clock In
(edge interval = beat, clamp 30–300, stale fallback); three
outputs with PPQ rates 4/2/8/12/6/3; fixed 5 ms 10 V pulses;
Run toggle (button + Run In edge) gating clock outputs and Run
Output; Reset phase clear. Standalone replica spot-checks
(rate periods, run toggling, reset alignment). Checkpoint.

## Phase 3 — groove engine
16-entry tables; delay queue; effective depth = swing ×
per-output amount × step interval; per-output application at
its own rate. Replica checks: offsets proportional to step
interval, triplet vs straight spacing, depth 0 = straight.
Checkpoint.

## Phase 4 — Ableton .agr import
libarchive gzip read (Rack SDK dependency, all platforms);
minimal XML attribute scan for MidiNoteEvent Time/Velocity and
Groove TimingAmount/VelocityAmount; grid inference (clip
length / note count) with 1/16 fallback; convert to 16-entry
custom table + spoken name; context menu Load/Clear/select;
malformed-file rejection without state change; JSON persistence
of the custom table. Checkpoint.

## Phase 5 — Panel, artwork, audit
180 x 380 SVG from frozen bands (exact coords pinned), labels
for all controls/jacks, creation order = panel order,
bounds/overlap/count audit script (10p/2i/4o = 16 widgets),
spot-check script. Rack Scanner source audit; resolve or
document heuristics per suite precedent. Checkpoint.

## Phase 6 — Sweeps, packaging, install
Mandatory per-build cycle: bug sweep (whole build) + fixes;
behaviour-preserving cleanup + clean rebuild;
accessibility/stability/reliability sweep; safe refinements
re-verified. Manifest ABI-major check (2.x). Package mac-arm64,
hash-verified clean install, plain copy to test-build location.
GitHub publish / live-machine copy ONLY on owner go-ahead.
MemoryWrites updates (project + suite). Owner ear tests per
checklist.
