#ifndef RINGBUF_H
#define RINGBUF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    RB_REJECT,    /* full: refuse new bytes (protects old data, producer must handle it) */
    RB_OVERWRITE  /* full: drop the oldest bytes (keeps latest data, e.g. telemetry) */
} rb_policy_t;

/* head and tail are free-running counters; only `& mask` turns them into indices.
 * count = head - tail works across wraparound because SIZE_MAX+1 is a multiple of the capacity.
 * Full (count == capacity) and empty (count == 0) are then distinct without wasting a slot.
 * Single-context only: not safe between an ISR and main code (use spsc.h for that). */
typedef struct {
    uint8_t    *buf;
    size_t      mask;     /* capacity - 1 */
    size_t      head;     /* next write position (producer) */
    size_t      tail;     /* next read position (consumer) */
    rb_policy_t policy;
    size_t      rejected;    /* bytes refused under RB_REJECT */
    size_t      overwritten; /* oldest bytes discarded under RB_OVERWRITE */
} rb_t;

/* capacity must be a power of two (>= 2). Returns false otherwise. */
bool rb_init(rb_t *rb, uint8_t *storage, size_t capacity, rb_policy_t policy);

size_t rb_capacity(const rb_t *rb);
size_t rb_count(const rb_t *rb);
size_t rb_space(const rb_t *rb);
bool   rb_is_empty(const rb_t *rb);
bool   rb_is_full(const rb_t *rb);

bool   rb_put(rb_t *rb, uint8_t byte);  /* false if rejected */
bool   rb_get(rb_t *rb, uint8_t *byte); /* false if empty */

/* Bulk: return the number of bytes accepted / delivered. Wraparound handled with at most two memcpy. */
size_t rb_write(rb_t *rb, const uint8_t *data, size_t len);
size_t rb_read(rb_t *rb, uint8_t *out, size_t len);

#endif
