# ISR budget — TIM3 update interrupt, 10 kHz (100 µs period)

Measured as PA6 pulse width (set on entry, cleared on exit), Lonely Binary
analyzer at 12 MS/s .

| Work in handler            | -O0 (µs) | % of 100 µs (duty) | -O2 (µs) | % | Capture |
|----------------------------|----------|-------------|----------|---|---------|
| empty (ack + marker only)  | 0.58     | 0.58        |          |   | docs/measurements/04-isr-empty-O0.png |
