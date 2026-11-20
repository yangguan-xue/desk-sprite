# Alert animation v1

- Status: draft; visual approval is pending.
- Runtime sprite sheet: `alert.png` (four 67x120 RGBA frames, horizontal order).
- Individual frames: `alert_1.png` through `alert_4.png` (67x120 RGBA).
- Entry animation: `alert-entry-v1.gif` (first two poses, 1 second, plays once).
- Observation animation: `alert-animation-v1.gif` (hold and side glances, 2 seconds, loops).
- Selected source: `alert-grid-candidate-v1.png` (2x2 transparent pose sheet).
- Pose order: raise head, hold alert, glance left, glance right. Play the entry once, then loop the observation animation.
- Previews and contact sheets are under `.local/alert-preview-v1/`.

The frames retain the Sakura design and place the feet on the same bottom anchor. This is an art candidate only; it does not claim firmware integration, hardware testing, or completion of TASK-026.
