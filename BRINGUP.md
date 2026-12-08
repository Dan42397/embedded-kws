# Bring-up log

Running notes on measurements, problems and causes. Newest at the bottom.

## 2026-10-28 — Step 2: register-level blink, flash, GDB

**Setup:** Nucleo-G474RE, OpenOCD 0.12.0 via on-board ST-LINK V3, arm-none-eabi-gdb.
System clock at reset = HSI16, 16 MHz.

**Flash:** `openocd -f board/st_nucleo_g4.cfg -c "program build/main.elf verify reset exit"`
→ Verified OK. OpenOCD erased the whole first 2 KB page before writing (flash erases by page).

**Reset state (`monitor reset halt`):** PC = 0x0800030C (Reset_Handler), MSP = 0x20020000
(top of RAM, loaded from word 0 of the vector table).

**Watching the toggle (breakpoint at main.c:27, `GPIOA->ODR ^= GPIO_ODR_OD5`):**

| Step | Command | GPIOA_ODR (0x48000014) | Meaning |
|---|---|---|---|
| at breakpoint | `x/1xw 0x48000014` | 0x00000000 | bit 5 = 0, PA5 low, LED off |
| after `next` | `x/1xw 0x48000014` | 0x00000020 | bit 5 = 1, PA5 high, LED on |
| `continue`, `next` | `x/1xw 0x48000014` | 0x00000000 | bit 5 back to 0, LED off |

0x20 = binary 0010 0000 = bit 5 = PA5. The XOR flips only that bit; the LED followed
each step.

**Problems and causes:**
q. `target extended-remote` timed out. Cause: the earlier OpenOCD had exited.
   Fix: run a plain `openocd -f board/st_nucleo_g4.cfg` and leave it running.
2. `break main` → "No symbol table is loaded". Cause: GDB started from the wrong folder.
   Fix: `file build/main.elf`.
3. A very short delay looked like "LED stuck on". Cause: toggling at kHz, which the eye
   averages. Lesson: check with the analyzer before assuming hardware is dead.

**To do:** measure the real blink period on the logic analyzer; read MODER and
RCC_AHB2ENR by address and check them against RM0440.


Step 3 entry

Configuration (the inputs):

Timer clock source and frequency: HSI, 16 MHz (reset default, SystemInit unchanged)
PSC = 15, ARR = 999, CCR1 = 250
Predicted: f = 16 MHz / 16 / 1000 = 1.000 kHz; duty = 250/1000 = 25.00 %; tick = 1 µs
Pin: PA5 = LD2, AF1 = TIM2_CH1 (DS12288 §4.11)

Measurement (the outputs):

Instrument: Lonely Binary 8-ch FX2 analyzer, Logic 2 / PulseView, sample rate used
Measured: 1.002 kHz, 25.05 % duty
Deviation and cause: +0.2 % → HSI ±1 % tolerance; +0.05 % → 1 µs sample quantization




## 4.1 — TIM3 update interrupt at 10 kHz: verifying the interrupt

**Configuration.** TIM3 on HSI 16 MHz, PSC = 15 (1 MHz ticks), ARR = 99 (100 µs period, 10 kHz).
UG to load, SR cleared, DIER.UIE set, NVIC priority 2, TIM3_IRQn enabled, CEN.
Handler `TIM3_IRQHandler` acknowledges with `TIM3->SR = ~TIM_SR_UIF` and nothing else.
RM0440 §30.5 (TIM2/3/4/5 registers), §7.4.17 (RCC_APB1ENR1), Cortex-M4 NVIC.

### Goal

Wanted to test that the interrupt is working

### Method

Used GDB to set breakpoint on the handler function

    monitor reset halt   (cpu is halted)

    Break TIM3_IRQHandler

    Continue (CPU is released runs program normally)

We see that the CPU halts, which confirms that the interrupt occurred (the CPU will halt upon the first interrupt that occurs and will stop just upon entry of the function) nothing in my code calls this function, so reaching it means the hardware chain delivered it.

    Clock -> counter -> wrap -> UIF -> UIE -> NVIC -> Vector table -> Function (handler I wrote)

### Checking the handler

Then we check that the handler is doing its job by checking UIF

We are checking the value at the address of TIM3->SR which is TIM3's status register which holds the timers interrupt flags
bit 0 is UIF (Update flag) it is 0 by default but is set to 1 upon counter wrap (UIF would set every 100 µs in our case)

    x/xw 0x40000410 → 0x1F, (SR: UIF )

(upon entry we find that bit 0 is 1 which is expected since every wrap sets the flag to 1)

Then we run next and check again after the handler executes its one line to update the flag

    x/xw 0x40000410 → 0x1F

Upon checking again we find no change UIF is still 1  (bit 0 is 1)

### Debugging

**Hypothesis:** only the CPU is halted, the peripherals are still running, so since TIM3 is still running, every 100us wrap UIF is set to 1, although no additional interrupt occurs because CPU is halted. The NVIC holds one pending request until the CPU resumes.

**Solution:**

Freeze TIM3 when the core halts. The chip has a debug register for exactly this

    set *(unsigned int *)0xE0042008 |= 2        // DBGMCU: freeze TIM3 whenever the core halts

(DBGMCU_APB1FZR1, bit 1 = TIM3 stops while halted; RM0440 §47.16.)

Then redo: continue, hit breakpoint, read 0x1F, next, should read → 0x1E   (bit 0 should be 0)


**Result:**

Upon doing this we find UIF to be 0 indicating that the handler is working (executing)

    x/xw 0x40000410 → 0x1E


### Prevention

set the relevant DBG_xxx_STOP bits at startup under `#ifdef DEBUG` for any timer whose flags I'll inspect; and treat "value changed while halted" as an instrument effect before suspecting the code.


4.2 / 4.3 
Measured the pulse of interrupt on the logic analyzer. 
Pulse duration / interrupt duration was 583ns = 0.58us (micro seconds) which is 0.58% duty (0.58% of the 100us period) (cpu share is 0.58%, cpu spent 0.58% of 100us period inside handler) 
interrupt interval was 99us 
Note that  hardware entry/exit of ~1.5 µs is outside the pulse; so ~98 µs of 100us period is true main-loop time 


Record it: empty ISR, -O0: 0.58 µs = 0.6 % of the 100 µs period. Plus the caveat: at 24 MS/s one sample is 42 ns, so ±1 sample is ±7 %; 583 could be anywhere from ~540 to ~625. Fine for the table.

99 µs between pulses — the 10 kHz, cross-checked. The 1 % short is the same HSI tolerance you saw on the PWM (your 1.002 kHz was +0.2 %; this reads −1 %, so either the analyzer rounded or the cursors landed a sample off; at 12–24 MS/s it should read 99.8 or so). Not a concern either way.


4.6

1. Interrupt latency vs execution time — which did you measure, and which matters to the control loop?
I measured execution time: a GPIO pulse from the handler's first instruction to its last — 0.25 µs empty, 0.6 µs with a counter increment, 35 µs with a 50-iteration loop, all at -O2. Latency is event-to-first-instruction: the core's ~12-cycle entry plus any time interrupts were masked or a higher-priority handler was running. The pulse doesn't show it, but I have two latency numbers: the ~1 µs my critical section masks interrupts in the main loop, and the timer reading CNT = 3 inside the handler — three ticks from wrap to that line, so roughly 1 µs of entry plus 2 µs of handler. A control loop feels the worst case of both as jitter, so you budget them separately: execution time against CPU share, latency against response deadline.

2. What breaks when an ISR runs too long?
First the main loop slows — my 35 µs handler cut it to 65 % and the LED sweep visibly stretched. Past the period it stops: with a 1.37 ms handler against a 100 µs period, UIF was already set again when the handler returned, the core tail-chained straight back in without ever returning to thread mode, the main loop got 0 %, and 13 of every 14 timer events were lost because the pending flag is one bit. The LED froze. On a real system that's dropped samples, starved lower-priority interrupts, and a watchdog reset. The fix is structural — acknowledge, capture, flag, exit — which became my ADR.

3. Why volatile, and what does it not protect you from?
volatile tells the compiler every read and write must go to memory — no caching in a register, no deleting a "redundant" access. Without it, while (isr_ticks < N) in main can spin on a stale register copy forever, and my benchmark loop would have been optimized away. It does not make an access indivisible, does not order it relative to other variables, and is not a lock. My three-field Sample struct is the example: volatile, yet the loop could read field one, take an interrupt, and read fields two and three from the next record. That needs a critical section; a single word needs std::atomic.

4. Why did -O2 change the number?
The CPU executes instructions, not C. At -O0 every variable lives in memory with redundant loads and a stack frame per function; at -O2 values stay in registers and constants are hoisted. The empty handler went 0.58 → 0.25 µs, the counter 1.25 → 0.6, the float MAC 1.58 → 0.75. The volatile loop barely moved, 35.4 → 35.0, and the disassembly showed why: volatile forces the load-add-store-load-compare-branch every iteration, so there was nothing to remove. Without volatile at -O2 the loop vanished entirely — the result was unused. So the number depends on the build, and the shipping build is the one that counts.

5. C++: why must an ISR in a .cpp file be extern "C", and what does std::atomic give you that volatile doesn't?
C++ mangles names to support overloading: TIM3_IRQHandler became _Z15TIM3_IRQHandlerv. The startup file's vector table references the plain name, so the linker left the weak Default_Handler — an infinite loop — in the table. First interrupt: LED frozen, PA6 flat, bt in Default_Handler, nm showing the mangled symbol. extern "C" makes the compiler emit the unmangled name. std::atomic<uint32_t> guarantees every access is indivisible and, with static_assert(is_always_lock_free), that the guarantee is a plain instruction rather than a lock — a lock in an ISR deadlocks against the code it interrupted. volatile promises only that the access happens; change the type to 64-bit and it silently tears, where the atomic version refuses to build.

6. C++: why make a critical section a RAII object?
A critical section is a disable/restore pair, and the classic failure is the restore never running — an early return, a branch nobody re-read — leaving interrupts off and the system dead. With RAII the disable is the constructor and the restore is the destructor, which C++ runs on every exit from the scope, so there's no line to forget. Two details make it correct: it saves PRIMASK and restores that value rather than blindly enabling, so nested sections and callers that already masked interrupts are left as they were; and copy/assignment are deleted so the destructor can't run twice. It costs nothing — the same two instructions as the manual version — and I measured the masked window at ~1 µs on PA7, which is the latency this pattern charges every interrupt.






