#include <atomic> // std::atomic
#include <cstdint>  // uint32_t
#include "stm32g4xx.h"   // TIM3, GPIOA, bit names

#include "isr.h"   // gives the declaration its extern "C" linkage



/* TIM3 handler in C++, with an atomic tick counter.
 *
 * (a) extern "C": C++ mangles names (TIM3_IRQHandler -> _Z15TIM3_IRQHandlerv).
 *     The vector table in startup_stm32g474xx.s looks for the plain name; without
 *     extern "C" the weak Default_Handler (an infinite loop) stays in the table
 *     and the first interrupt hangs the system.
 * (b) std::atomic<uint32_t>: every access is a real, indivisible memory operation.
 *     volatile only forbids caching; atomic also forbids tearing, and the
 *     Volatile forces the program to always read its latest value directly from memory rather than relying on a locally stored copy
 *     (such as in a CPU register), but it does not provide other thread-safety guarantees like atomicity or mutual exclusion
 */


static volatile float  acc = 0.0f;     // the float from 4.4
static volatile Sample shared;         // the record the ISR fills — 3 words

class CriticalSection {
    uint32_t saved_;                   // what PRIMASK was before we touched it
public:
    CriticalSection()                  // runs when a CriticalSection is declared
        : saved_(__get_PRIMASK())      //   remember current state (0 = interrupts on, 1 = off)
    { __disable_irq(); }               //   set PRIMASK: no interrupts from here
    ~CriticalSection()                 // runs when it goes out of scope, on every path
    { __set_PRIMASK(saved_); }         //   put PRIMASK back exactly as it was — restore, not enable
    CriticalSection(const CriticalSection&) = delete;            // no copies:
    CriticalSection& operator=(const CriticalSection&) = delete; // a copy would run ~ twice
};

extern "C" void isr_sample_get(Sample *out)
{
    GPIOA->BSRR = GPIO_BSRR_BS7;       // PA7 high
    CriticalSection cs;                // interrupts off — constructor just ran
    out->ticks = shared.ticks;         // three copies; nothing can land between them
    out->cnt   = shared.cnt;
    out->acc   = shared.acc;
    GPIOA->BSRR = GPIO_BSRR_BR7;       // PA7 low 
}                                      // cs destroyed here — interrupts restored



std::atomic<uint32_t> isr_ticks{0};
// One 32-bit word in RAM. The type tells the compiler: every access is a real memory
// operation (never cached in a register) and indivisible (never torn). {0} = start at zero.



extern "C" void TIM3_IRQHandler(void)
{
    /* Runs every 100 us. The name must match the vector table entry in
     * startup_stm32g474xx.s; defining it here replaces the weak Default_Handler. */
    
    // UIF is 1 upon interrupt

    GPIOA->BSRR = GPIO_BSRR_BS6;    // 1. PA6 goes high.  "ISR started."

    TIM3->SR = ~TIM_SR_UIF;   /* acknowledge: write 0 to UIF, Clear the wrap flag. Plain '=', not '&=' —
                                     a read-modify-write could erase another flag that
                                     set between the read and the write. */
    
    isr_ticks.fetch_add(1, std::memory_order_relaxed);  // "increment the counter and this is a shared counter and choose cheapest safe ordering because we dont need fencing here"
    // fetch_add is the atomic "add to this variable" operation on a std::atomic. It adds a number to the variable as one indivisible step and returns the value the variable had before the addition.

    acc = acc * 0.999f + 0.5f; // make it bounded to 500 to avoid overflow. 
    shared.ticks = isr_ticks.load(std::memory_order_relaxed);
    shared.cnt   = TIM3->CNT;
    shared.acc   = acc;

    GPIOA->BSRR = GPIO_BSRR_BR6;    // 4. PA6 goes low.   "ISR finished."
}


uint32_t isr_ticks_get(void)
{
    return isr_ticks.load(std::memory_order_relaxed);
}


