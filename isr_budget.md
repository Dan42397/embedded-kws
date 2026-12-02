# ISR budget — TIM3 update interrupt, 10 kHz (100 µs period)

Measured as PA6 pulse width (set on entry, cleared on exit), Lonely Binary logic analyzer at 12 MS/s .

Measured as PA6 pulse width (BSRR set on entry, cleared on exit), Lonely Binary
analyzer at 24 MS/s (±42 ns). Execution time only; hardware entry/exit (~12 + ~12
cycles) falls outside the pulse. Each row adds its work to the empty handler;
rows are measured independently (previous work removed) unless noted.

| Work in handler           | Code                                              | -O0 (µs) | % of 100 µs | -O2 (µs) | % | Capture                                  |
|---------------------------|---------------------------------------------------|----------|-------------|----------|---|------------------------------------------|
| empty (ack + marker only) | `TIM3->SR = ~TIM_SR_UIF;`                         | 0.58     | 0.58        |          |   | docs/measurements/04-isr-empty-O0.png    |
| counter increment         | `isr_ticks++;` (volatile uint32_t, file scope)    | 1.25     | 1.25        |          |   | docs/measurements/04-isr-counter-O0.png  |
| short loop                | `for (volatile uint32_t i = 0; i < 50; i++) {}`   | 35.42    | 35.4        |          |   | docs/measurements/04-isr-loop50-O0.png   |
| float multiply-add        | `acc = acc * 1.0001f + 0.5f;` (volatile float)    | 1.58     | 1.58        |          |   | docs/measurements/04-isr-float-O0.png    |
| long loop (overrun)       | `for (volatile uint32_t i = 0; i < 2000; i++) {}` | > 100    | overrun     |          |   | docs/measurements/04-isr-overrun-O0.png  |

## Notes

- **counter increment** — cheapest real work: load, add, store (~11 cycles above
  the floor). First shared variable between ISR and main loop; `volatile` so the
  loop re-reads it. See 4.6 for what volatile does not guarantee.
- **short loop** — (35.42 − 0.58) / 50 ≈ 0.70 µs ≈ 11 cycles per iteration at -O0
  with a volatile counter: two loads, compare, add, store, taken branch. Matches
  the estimate used for `delay_rough` in Step 3.4. Main loop visibly slower: the
  LED breath stretched from ~1 s to ~1.5 s.
- **float MAC** — first pulse after reset is longer than the rest (lazy FPU
  stacking: the 16 FP registers are saved on first FPU use in a handler).
  First pulse: ___ µs; steady state: 1.58 µs.
- **overrun** — ~2000 × 11 cycles ≈ 1.4 ms of work in a 100 µs period. PA6 stays
  high; the NVIC re-enters the handler the moment it returns because UIF is
  already set again; main loop never runs, LED frozen. Removed after capture.
