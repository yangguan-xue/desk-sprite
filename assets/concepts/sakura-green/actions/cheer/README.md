# Cheer animation v3

- Status: visually approved and frozen by the user on 2026-12-22.
- Frame size: `80x120` RGBA (display `93x140` at `x=73..166`, fully within SPEC-011 stage `x=60..179`).
- Runtime sprite sheet: `cheer-v3.png` (six `80x120` RGBA frames, horizontal order, `480x120`).
- Individual frames: `cheer-v3-01.png` through `cheer-v3-06.png` (`80x120` RGBA).
- Entrance preview: `cheer-animation-v3.gif` (six poses, 1.5 seconds: 200/200/250/250/200/400 ms).
- Regeneration reference: `cheer-grid-candidate-v1.png` (six-panel transparent source, scaled uniformly at `0.246`).
- Pose order: crouch, rise, jump (`gap=6px`), descend (`gap=2px`), land, settle into a smile (`height=113px`, matching `meeting-v2` `116px` / `alert-v3` `115px` / `sigh` `110px`).
- Meeting quiet variant: hold frame 6; omit the crouch, jump, and landing frames.
- In-room previews and contact sheet are generated under `.local/cheer-preview-v3/`.

The frames preserve the existing Sakura character design and foot anchor. This is an art candidate approval only; it does not claim firmware integration, hardware testing, or completion of TASK-026.

## History

- v2 intermediate draft (`cheer-v2*`) was removed on 2026-12-22 after approving v3.
- v1 (`cheer.png`, `cheer_1..6.png`, `cheer-animation-v1.gif`) stayed inside `67x120` (`cheer_6` height `93px`, `gap=1px`) and is retained for comparison.
