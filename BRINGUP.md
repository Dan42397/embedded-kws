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
