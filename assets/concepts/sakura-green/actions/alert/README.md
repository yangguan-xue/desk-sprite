# Alert animation v2

- Status: draft; visual approval is pending.
- Editable LibreSprite source: `alert-animation-v2.ase`.
- Runtime sprite sheet: `alert-v2.png` (four 67x120 RGBA frames, horizontal order).
- Individual frames: `alert-v2-01.png` through `alert-v2-04.png`.
- Entry preview: `alert-entry-v2.gif` (idle stance to raised alert pose, 1 second).
- Observation preview: `alert-observe-v2.gif` (left/right glances, 2-second loop).
- Timeline: idle, raised alert, glance left, glance right.
- Frame durations: 500ms, 500ms, 1000ms, 1000ms.
- Regenerate with `python3 tools/build_alert_animation.py`; LibreSprite must be installed or selected with `LIBRESPRITE`.

The sequence uses the firmware idle sprite for its first pose and preserves the alert poses' foot anchor. It is an art candidate only; it does not claim firmware integration, hardware testing, or completion of TASK-026.

## History

- v1 remains in the original `alert.png`, individual frames, and GIF previews for comparison.
- v2 replaces the near-duplicate front-facing entrance frames with a clear idle-to-alert entrance and keeps the observation loop separate.
