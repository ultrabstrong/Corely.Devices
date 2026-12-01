# More Pulse Shapes

**Status: released in 1.1.0.**

## Why

A pulse was a sine: dark, up to full, back to dark, symmetric, and always starting dark. Some lights want a shape that tells you something by how it moves, and a status light wants to show the moment it turns on:

- **Start lit**: a pulse that starts at full, so a light is visible at once.
- **Ramp**: dark, climbing gradually and then faster to full, then dark at once. Reads as "building up".
- **Heartbeat**: a quick rise and a slow fade.

## As Built

- `start_degrees` on `Led.pulse()`, `Led.pulsing()`, `RgbLed.pulse()` and `RgbLed.pulsing()`: where on the cycle the pulse starts, 0 dark and 180 full, any angle wrapping. Defaults to 0, so existing users see no change.
- `shape` on the same four: any function from a fraction of the cycle (0 to 1) to a level (0 to 1), defaulting to `sine_wave`. The shapes are functions rather than names, so a new one needs no change to Corely.
- `ramp_wave` is a tangent, `tan(f * 1.3) / tan(1.3)`: a quarter of full brightness at half way, then rushing to full. Scaling by `tan(1.3)` makes it reach exactly full at the end of the cycle without running to infinity.
- `heartbeat_wave` rises linearly over the first 15% of the cycle and fades as a square over the rest.
