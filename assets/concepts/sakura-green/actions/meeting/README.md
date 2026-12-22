# Meeting animation v2

- Status: visually approved and frozen by the user on 2026-12-22.
- Editable LibreSprite source: `meeting-animation-v2.ase`.
- High-res transparent reference sheet: `meeting-grid-candidate-v2.png`.
- Runtime sprite sheet: `meeting-v2.png` (two 67x120 RGBA frames, horizontal order).
- Runtime-sized frame exports: `meeting-v2-01.png` and `meeting-v2-02.png` (67x120 RGBA).
- Preview: `meeting-animation-v2.gif` (5075ms open eyes, 225ms blink; 5.3s loop).
- Pose: calm standing posture with hands held together in front of the skirt; no typing, jumping, or active gesture.
- Proportions and palette match `character-reference-v1.png` (`IDLE`), `coding`, `alert-v2`, `sigh`, and `sleep` (character height 116px, foot anchored at `y=119`). Blink frame uses pixel-locked body geometry with only the eye region blended to eliminate jitter.
- Generated in-room previews are kept under `.local/meeting-preview-v2/`.

This is a quiet meeting-state concept and does not claim firmware integration, hardware testing, or completion of TASK-026.

## History

- v1 (`meeting_1.png`, `meeting_2.png`, `meeting-animation-v1.ase`, `meeting-animation-v1.gif`) reused the original `idle` frames and is retained for comparison.
- Untracked `meeting-pose-temp.png` at the repo root was not used because its slimmer ~4-head proportions did not match the other action animations.
