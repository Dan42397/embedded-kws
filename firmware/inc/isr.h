#ifndef ISR_H
#define ISR_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif


/* Tick counter maintained by TIM3_IRQHandler (one tick = 100 us).
 * Read via this function because main.c is C and cannot see a std::atomic. */
uint32_t isr_ticks_get(void);

typedef struct { uint32_t ticks; uint32_t cnt; float acc; } Sample;   // the 3-word record
void isr_sample_get(Sample *out);                                     // "copy it safely into *out"

#ifdef __cplusplus
}
#endif
#endif /* ISR_H */
