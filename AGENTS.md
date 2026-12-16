# Groove Time — project notes

Final owner name (2026-12-16): **Groove Time** (slug
`GrooveTime`). Simple accessible clock: BPM + Swing, three clock
outputs each with its own rate selector (16th, 8th, 32nd, 32nd
triplet, 16th triplet, 8th triplet) and per-output Groove Amount,
Run/Reset buttons, Clock In, Run In, Clock Out 1–3, Run Out.
Free-running by nature; Run starts/stops the clock and Run
Output; external Clock In tempo is followed. Groove system:
26 named groove templates (MPC-style drum machines, garage/
dubstep/reggae/cumbia, house/techno, jungle, trap, amapiano, …)
selected from the context menu, plus import of Ableton groove
files (.agr). Original suite design (owner-locked 2026-12-16).
Design contract: `GrooveTime_Design_Spec.md`; frozen controls:
`GrooveTime_Control_Spec.md`; build phases:
`GrooveTime_Implementation_Plan.md`; owner ear tests:
`GrooveTime_Acceptance_Checklist.md`.

**Owner description supplied:** owner-dictated 2026-12-16,
corrected with owner approval, in README.md; manifest line:
"Accessible BPM clock with three outputs, assignable rates, and groove templates." Never alter locked wording beyond approved
corrections.

Suite rules in the workspace root AGENTS.md apply in full
(RackAccess first, standard widgets, creation order = panel
order, real-unit spoken values, append-only enums, manifest
ABI-major gate, mandatory per-build completion cycle). Build
procedure: default suite rule — GitHub publish and live-machine
copy only on the owner's explicit go-ahead. Compact 12 HP
panel (owner-approved; no focused editor needed).

## Clean-room rules (binding)

Groove tables are our own style-character approximations of
well-known feels (MPC-style percentage swing maths, genre
shuffle figures from public discussion). Ableton .agr support
parses user-supplied files only: no Ableton groove content is
ever bundled, and the module name/panel carry no Ableton
branding or implied affiliation; the format support is
described factually as compatibility in the README.

## Mandatory build completion cycle
After every build, without exception: bug sweep + fixes;
behaviour-preserving cleanup with clean rebuild;
accessibility/stability/reliability sweep; safe refinements
re-verified. Only when all pass: manifest ABI-major check,
hash-verified clean install, plain package to default
test-build location; GitHub publish and live-machine copy
only on owner explicit go-ahead/request. Full rule: suite
AGENTS.md `## Mandatory per-build completion cycle`.
