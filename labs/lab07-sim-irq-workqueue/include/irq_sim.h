#ifndef IRQ_SIM_H
#define IRQ_SIM_H

#include "ksync.h"

typedef enum { IRQ_NONE = 0, IRQ_HANDLED = 1 } irqreturn_t;
typedef irqreturn_t (*irq_handler_t)(int irq, void *dev_id);

enum { IRQ_ERR_INVAL = -22, IRQ_ERR_BUSY = -16 };
#define IRQ_LINES 4u

int request_irq(unsigned irq, irq_handler_t handler, const char *name, void *dev_id);
void free_irq(unsigned irq, void *dev_id);
irqreturn_t irq_dispatch(unsigned irq); /* what the interrupt controller does */

/* The "hardware": a data register plus the time at which the interrupt line was raised. */
struct sim_hw {
    atomic_uint data;
    _Atomic uint64_t t_raise_ns; /* simulation-only side channel for latency measurement */
};

/* A thread playing the role of the device and interrupt controller. */
struct irq_source {
    struct sim_hw *hw;
    unsigned irq;
    unsigned paced;     /* interrupts sent with period_us between them */
    unsigned burst;     /* then this many back to back */
    unsigned period_us;
    pthread_t thread;
};

int irq_source_start(struct irq_source *src);
void irq_source_join(struct irq_source *src);
unsigned irq_source_total(const struct irq_source *src);
uint32_t irq_source_value(unsigned seq); /* value the hardware produces for interrupt number seq (from 1) */

/* Single-producer (ISR) / single-consumer (bottom half) ring, lock-free. */
#define IRQ_RING_SIZE 64u /* power of two */

struct irq_sample {
    uint32_t seq, value;
    uint64_t t_raise, t_top;
};

struct irq_ring {
    struct irq_sample buf[IRQ_RING_SIZE];
    atomic_uint head; /* written by the producer only */
    atomic_uint tail; /* written by the consumer only */
};

void irq_ring_init(struct irq_ring *r);
bool irq_ring_push(struct irq_ring *r, const struct irq_sample *s);
bool irq_ring_pop(struct irq_ring *r, struct irq_sample *out);

#endif
