#include "irq_sim.h"

static struct {
    irq_handler_t handler;
    void *dev_id;
    const char *name;
} g_irq[IRQ_LINES];
static spinlock_t g_irq_lock = { ATOMIC_FLAG_INIT };

int request_irq(unsigned irq, irq_handler_t handler, const char *name, void *dev_id)
{
    if (irq >= IRQ_LINES || handler == NULL) {
        return IRQ_ERR_INVAL;
    }
    int rc = 0;
    spin_lock(&g_irq_lock);
    if (g_irq[irq].handler != NULL) {
        rc = IRQ_ERR_BUSY;
    } else {
        g_irq[irq].handler = handler;
        g_irq[irq].dev_id = dev_id;
        g_irq[irq].name = name;
    }
    spin_unlock(&g_irq_lock);
    return rc;
}

/* The real free_irq() also waits for a running handler to finish (synchronize_irq). Here the caller
 * joins the interrupt source first, which gives the same guarantee. */
void free_irq(unsigned irq, void *dev_id)
{
    if (irq >= IRQ_LINES) {
        return;
    }
    spin_lock(&g_irq_lock);
    if (g_irq[irq].dev_id == dev_id) {
        g_irq[irq].handler = NULL;
        g_irq[irq].dev_id = NULL;
        g_irq[irq].name = NULL;
    }
    spin_unlock(&g_irq_lock);
}

irqreturn_t irq_dispatch(unsigned irq)
{
    if (irq >= IRQ_LINES) {
        return IRQ_NONE;
    }
    spin_lock(&g_irq_lock);
    irq_handler_t h = g_irq[irq].handler;
    void *dev = g_irq[irq].dev_id;
    spin_unlock(&g_irq_lock);
    return (h != NULL) ? h((int)irq, dev) : IRQ_NONE; /* handler runs outside the table lock */
}

uint32_t irq_source_value(unsigned seq)
{
    return seq * 7u + 3u;
}

unsigned irq_source_total(const struct irq_source *src)
{
    return src->paced + src->burst;
}

static void *source_main(void *arg)
{
    struct irq_source *src = arg;
    unsigned total = irq_source_total(src);
    for (unsigned i = 1; i <= total; i++) {
        if (i <= src->paced) {
            sleep_us(src->period_us);
        }
        atomic_store(&src->hw->data, irq_source_value(i));
        atomic_store(&src->hw->t_raise_ns, now_ns());
        (void)irq_dispatch(src->irq);
    }
    return NULL;
}

int irq_source_start(struct irq_source *src)
{
    return kthread_run(&src->thread, source_main, src);
}

void irq_source_join(struct irq_source *src)
{
    kthread_stop(src->thread);
}

void irq_ring_init(struct irq_ring *r)
{
    atomic_init(&r->head, 0);
    atomic_init(&r->tail, 0);
}

bool irq_ring_push(struct irq_ring *r, const struct irq_sample *s)
{
    unsigned h = atomic_load_explicit(&r->head, memory_order_relaxed);
    unsigned t = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (h - t >= IRQ_RING_SIZE) {
        return false; /* full: an ISR cannot wait, so the caller counts a drop */
    }
    r->buf[h % IRQ_RING_SIZE] = *s;
    atomic_store_explicit(&r->head, h + 1, memory_order_release);
    return true;
}

bool irq_ring_pop(struct irq_ring *r, struct irq_sample *out)
{
    unsigned t = atomic_load_explicit(&r->tail, memory_order_relaxed);
    unsigned h = atomic_load_explicit(&r->head, memory_order_acquire);
    if (h == t) {
        return false;
    }
    *out = r->buf[t % IRQ_RING_SIZE];
    atomic_store_explicit(&r->tail, t + 1, memory_order_release);
    return true;
}
