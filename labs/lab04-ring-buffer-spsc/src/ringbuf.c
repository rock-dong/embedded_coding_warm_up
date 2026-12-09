#include "ringbuf.h"

#include <string.h>

static size_t min_size(size_t a, size_t b)
{
    return a < b ? a : b;
}

static void copy_in(rb_t *rb, const uint8_t *data, size_t n)
{
    size_t idx = rb->head & rb->mask;
    size_t first = min_size(n, rb->mask + 1u - idx);
    memcpy(rb->buf + idx, data, first);
    memcpy(rb->buf, data + first, n - first); /* second segment is empty when no wrap */
    rb->head += n;
}

bool rb_init(rb_t *rb, uint8_t *storage, size_t capacity, rb_policy_t policy)
{
    if (rb == NULL || storage == NULL || capacity < 2u || (capacity & (capacity - 1u)) != 0u) {
        return false;
    }
    memset(rb, 0, sizeof *rb);
    rb->buf = storage;
    rb->mask = capacity - 1u;
    rb->policy = policy;
    return true;
}

size_t rb_capacity(const rb_t *rb) { return rb->mask + 1u; }
size_t rb_count(const rb_t *rb)    { return rb->head - rb->tail; }
size_t rb_space(const rb_t *rb)    { return rb_capacity(rb) - rb_count(rb); }
bool   rb_is_empty(const rb_t *rb) { return rb->head == rb->tail; }
bool   rb_is_full(const rb_t *rb)  { return rb_count(rb) == rb_capacity(rb); }

bool rb_put(rb_t *rb, uint8_t byte)
{
    return rb_write(rb, &byte, 1u) == 1u;
}

bool rb_get(rb_t *rb, uint8_t *byte)
{
    return rb_read(rb, byte, 1u) == 1u;
}

size_t rb_write(rb_t *rb, const uint8_t *data, size_t len)
{
    if (rb == NULL || data == NULL || len == 0u) {
        return 0u;
    }
    size_t space = rb_space(rb);
    if (rb->policy == RB_REJECT) {
        size_t n = min_size(len, space);
        rb->rejected += len - n;
        copy_in(rb, data, n);
        return n;
    }
    if (len > rb_capacity(rb)) { /* only the newest `capacity` bytes can survive */
        size_t skip = len - rb_capacity(rb);
        rb->overwritten += skip;
        data += skip;
        len -= skip;
    }
    if (len > space) {
        size_t drop = len - space;
        rb->tail += drop;
        rb->overwritten += drop;
    }
    copy_in(rb, data, len);
    return len;
}

size_t rb_read(rb_t *rb, uint8_t *out, size_t len)
{
    if (rb == NULL || out == NULL || len == 0u) {
        return 0u;
    }
    size_t n = min_size(len, rb_count(rb));
    size_t idx = rb->tail & rb->mask;
    size_t first = min_size(n, rb_capacity(rb) - idx);
    memcpy(out, rb->buf + idx, first);
    memcpy(out + first, rb->buf, n - first);
    rb->tail += n;
    return n;
}
