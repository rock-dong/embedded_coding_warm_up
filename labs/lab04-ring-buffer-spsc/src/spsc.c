#include "spsc.h"

#include <string.h>

static size_t min_size(size_t a, size_t b)
{
    return a < b ? a : b;
}

bool spsc_init(spsc_t *q, uint8_t *storage, size_t capacity)
{
    if (q == NULL || storage == NULL || capacity < 2u || (capacity & (capacity - 1u)) != 0u) {
        return false;
    }
    atomic_init(&q->head, 0u);
    atomic_init(&q->tail, 0u);
    q->buf = storage;
    q->mask = capacity - 1u;
    return true;
}

size_t spsc_write(spsc_t *q, const uint8_t *data, size_t len)
{
    size_t head = atomic_load_explicit(&q->head, memory_order_relaxed);
    size_t tail = atomic_load_explicit(&q->tail, memory_order_acquire);
    size_t n = min_size(len, (q->mask + 1u) - (head - tail));
    size_t idx = head & q->mask;
    size_t first = min_size(n, q->mask + 1u - idx);
    memcpy(q->buf + idx, data, first);
    memcpy(q->buf, data + first, n - first);
    atomic_store_explicit(&q->head, head + n, memory_order_release);
    return n;
}

size_t spsc_read(spsc_t *q, uint8_t *out, size_t len)
{
    size_t tail = atomic_load_explicit(&q->tail, memory_order_relaxed);
    size_t head = atomic_load_explicit(&q->head, memory_order_acquire);
    size_t n = min_size(len, head - tail);
    size_t idx = tail & q->mask;
    size_t first = min_size(n, q->mask + 1u - idx);
    memcpy(out, q->buf + idx, first);
    memcpy(out + first, q->buf, n - first);
    atomic_store_explicit(&q->tail, tail + n, memory_order_release);
    return n;
}

size_t spsc_count(spsc_t *q)
{
    size_t head = atomic_load_explicit(&q->head, memory_order_acquire);
    size_t tail = atomic_load_explicit(&q->tail, memory_order_acquire);
    return head - tail;
}
