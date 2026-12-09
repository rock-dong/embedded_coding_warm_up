#ifndef SPSC_H
#define SPSC_H

#include <stdalign.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Lock-free single-producer / single-consumer byte queue.
 * Rules that make it correct without a lock:
 *  - only the producer writes `head`, only the consumer writes `tail`;
 *  - a side loads its own index relaxed and the other side's index with acquire;
 *  - an index is published with release AFTER the data copy / read is finished.
 * Overflow policy is reject only: overwriting would make the producer write `tail` (breaks SPSC).
 * head and tail sit on separate cache lines to avoid false sharing between cores. */
typedef struct {
    alignas(64) _Atomic size_t head;
    alignas(64) _Atomic size_t tail;
    alignas(64) uint8_t *buf;
    size_t mask;
} spsc_t;

bool   spsc_init(spsc_t *q, uint8_t *storage, size_t capacity); /* capacity: power of two */
size_t spsc_write(spsc_t *q, const uint8_t *data, size_t len);  /* producer thread/ISR only */
size_t spsc_read(spsc_t *q, uint8_t *out, size_t len);          /* consumer thread only */
size_t spsc_count(spsc_t *q);

#endif
