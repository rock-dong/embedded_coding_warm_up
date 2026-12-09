#ifndef WORKQUEUE_H
#define WORKQUEUE_H

#include "ksync.h"

struct work_struct;
typedef void (*work_func_t)(struct work_struct *work);

struct work_struct {
    struct work_struct *next;
    work_func_t func;
    atomic_bool pending; /* queued and not yet started */
};

#define INIT_WORK(w, f)                 \
    do {                                \
        (w)->next = NULL;               \
        (w)->func = (f);                \
        atomic_init(&(w)->pending, false); \
    } while (0)

/* Caller owns the storage: no heap use. */
struct workqueue_struct {
    wait_queue_head_t wait; /* its lock protects everything below */
    struct work_struct *head, *tail;
    bool busy;
    bool stopping;
    unsigned executed;
    pthread_t thread;
    const char *name;
};

int create_workqueue(struct workqueue_struct *wq, const char *name);
/* false if this work is already pending (requests coalesce, like Linux). */
bool queue_work(struct workqueue_struct *wq, struct work_struct *work);
void flush_workqueue(struct workqueue_struct *wq);
void destroy_workqueue(struct workqueue_struct *wq); /* drains, stops and joins the worker */

#endif
