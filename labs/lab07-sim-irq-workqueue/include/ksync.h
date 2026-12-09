#ifndef KSYNC_H
#define KSYNC_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define container_of(ptr, type, member) ((type *)(void *)((char *)(ptr) - offsetof(type, member)))

uint64_t now_ns(void);
void sleep_us(unsigned us);

/* Spinlock on a C11 atomic_flag. A real kernel spin_lock also disables preemption (and
 * spin_lock_irqsave disables local interrupts) so the holder cannot be descheduled while others spin.
 * In user space the holder CAN be preempted, so spinners may burn a whole time slice: only for tiny sections. */
typedef struct {
    atomic_flag flag;
} spinlock_t;

void spin_lock_init(spinlock_t *l);
void spin_lock(spinlock_t *l);
void spin_unlock(spinlock_t *l);

/* wait_queue: a mutex + condition variable. The condition is re-checked under the lock, so a
 * wake_up() between "check" and "sleep" cannot be lost. */
typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t cv;
} wait_queue_head_t;

void init_waitqueue_head(wait_queue_head_t *wq);
void destroy_waitqueue_head(wait_queue_head_t *wq);
void wake_up(wait_queue_head_t *wq);
void wq_deadline(struct timespec *ts, unsigned ms);

#define wait_event(wq, cond)                                   \
    do {                                                       \
        pthread_mutex_lock(&(wq)->lock);                       \
        while (!(cond)) {                                      \
            pthread_cond_wait(&(wq)->cv, &(wq)->lock);         \
        }                                                      \
        pthread_mutex_unlock(&(wq)->lock);                     \
    } while (0)

/* ok = true if cond became true before the timeout. Keeps the demo from hanging forever. */
#define wait_event_timeout(wq, cond, ms, ok)                                              \
    do {                                                                                  \
        struct timespec ts__;                                                             \
        wq_deadline(&ts__, (ms));                                                         \
        pthread_mutex_lock(&(wq)->lock);                                                  \
        (ok) = true;                                                                      \
        while (!(cond)) {                                                                 \
            if (pthread_cond_timedwait(&(wq)->cv, &(wq)->lock, &ts__) != 0) {             \
                (ok) = (cond);                                                            \
                break;                                                                    \
            }                                                                             \
        }                                                                                 \
        pthread_mutex_unlock(&(wq)->lock);                                                \
    } while (0)

/* Thread wrappers that count creations and joins, to prove there are no leaked threads. */
int kthread_run(pthread_t *t, void *(*fn)(void *), void *arg);
void kthread_stop(pthread_t t);
int kthreads_alive(void);

#endif
