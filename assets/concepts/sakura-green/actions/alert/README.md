# Alert animation v3

- Status: visually approved and frozen by the user on 2026-12-22.
- Editable LibreSprite source: `alert-animation-v3.ase`.
- Runtime sprite sheet: `alert-v3.png` (four 67x120 RGBA frames, horizontal order).
- Individual frames: `alert-v3-01.png` through `alert-v3-04.png`.
- Entry preview: `alert-entry-v3.gif` (unified quiet standing pose to raised alert pose, 1 second).
- Observation preview: `alert-observe-v3.gif` (left/right glances, 2-second loop).
- Timeline: unified standing (`meeting-v2-01.png`), raised alert, glance left, glance right.
- Frame durations: 500ms, 500ms, 1000ms, 1000ms.
- Regenerate with `python3 tools/build_alert_animation.py`; LibreSprite must be installed or selected with `LIBRESPRITE`.

The sequence replaces the old hard-outline `idle` entry frame with the new-style `meeting-v2-01.png` pose so outline weight, head-to-body ratio, and foot anchor stay consistent across all four frames. It is an art candidate only; it does not claim firmware integration, hardware testing, or completion of TASK-026.

## History

- v2 (`alert-v2.png`, `alert-v2-01..04.png`, `alert-animation-v2.ase`, `alert-entry-v2.gif`, `alert-observe-v2.gif`) used the original hard-outline `idle` sprite for frame 1 and is retained for comparison.
- v1 (`alert.png`, `alert_1..4.png`, `alert-animation-v1.gif`, `alert-entry-v1.gif`) remains for comparison.
