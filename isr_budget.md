# ISR budget — TIM3 update interrupt, 10 kHz (100 µs period)

Measured as PA6 pulse width (set on entry, cleared on exit), Lonely Binary logic analyzer at 12 MS/s .

Measured as PA6 pulse width (BSRR set on entry, cleared on exit), Lonely Binary
analyzer at 24 MS/s (±42 ns). Execution time only; hardware entry/exit (~12 + ~12
cycles) falls outside the pulse. Each row adds its work to the empty handler;
rows are measured independently (previous work removed) unless noted.

| Work in handler           | Code                                              | -O0 (µs) | % of 100 µs | -O2 (µs) | % | Capture                                  | -O2 explanation  |
|---------------------------|---------------------------------------------------|----------|-------------|----------|---|------------------------------------------| --- |
| empty (ack + marker only) | `TIM3->SR = ~TIM_SR_UIF;`                         | 0.58     | 0.58        |     0.25     |0.25   | docs/measurements/04-isr-empty-O0.png    |  |
| counter increment         | `isr_ticks++;` (volatile uint32_t, file scope)    | 1.25     | 1.25        |    0.583-0.667  |  0.583-0.667 | docs/measurements/04-isr-counter-O0.png  | one load, one add, one store; the -O0 redundancy gone |
| short loop                | `for (volatile uint32_t i = 0; i < 50; i++) {}`   | 35.42    | 35.4        |         35 |  35 |docs/measurements/04-isr-loop50-O2.png   | b/c volatile pins i to memory, nothing to optimize  |
| float multiply-add        | `acc = acc * 1.0001f + 0.5f;` (volatile float)    | 1.58     | 1.58        |   0.75       |0.75   | docs/measurements/04-isr-float-O0.png    |  |
| long loop (overrun)       | `for (volatile uint32_t i = 0; i < 2000; i++) {}` | > 100    | overrun     |  1.37ms     |   | docs/measurements/04-isr-overrun-O0.png  |  |  

## -O2 Notes 
for the 2000 iteration loop I measured 1.37ms high, 917ns between pulses, 99.93 % duty (13 of 14 updates events lost) (main loop share 0%) 
2000 iterations × ~11 cycles per loop × 62.5 ns = 1.375 ms. Arithmetic checks.
Yes, it's an overrun by ~14×  fourteen timer wraps (100us each) happen during one handler. UIF is a single bit, so thirteen of those fourteen interrupts are simply lost — the NVIC only remembers "pending," not "pending 13 times." The handler returns, the pending bit is set, the CPU goes straight back in.
The 917 ns gap is the clever part. It's not main-loop time. When a handler returns with another interrupt already pending, the Cortex-M4 doesn't unstack registers, return to main, and re-stack; it tail-chains — jumps directly from one handler to the next in ~6 cycles. Your gap is exit instructions + tail-chain + the handler's first few instructions before the BSRR store: about 15 cycles ≈ 0.9 µs. You've captured tail-chaining on an analyzer, which is a thing most people only read about in the TRM.
the main loop is getting 0 %, The CPU never leaves handler mode. The LED is dead because main is never resumed at all. If the main loop were getting even 0.07 %, the sweep would advance (very slowly) and the LED would eventually change.


Flash Latency 
FLASH_ACR = 	0x00040601 ; LATENCY (bits 3:0) = 1 wait states at 16 MHz.
CPU is waiting one extra cycle on every flash access (30–40 ns at best, and at 16 MHz the table in RM0440 §3.3.3 says you need 0 (Range 1, ≤ 20 MHz → 0 WS). So every instruction fetch has been paying a stall it didn't need to — 
so to improve speed, we can set latency to 0 (would only improve thigns that acess flash memory, for instance the short loop with latency of 0 had no difference compared to latency of 1 since flash emmeory is not being accessed at all) 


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


