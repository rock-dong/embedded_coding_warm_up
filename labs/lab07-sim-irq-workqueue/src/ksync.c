#include "ksync.h"

#include <sched.h>
#include <time.h>

uint64_t now_ns(void)
{
    struct timespec ts;
    (void)timespec_get(&ts, TIME_UTC);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

void wq_deadline(struct timespec *ts, unsigned ms)
{
    (void)timespec_get(ts, TIME_UTC);
    uint64_t ns = (uint64_t)ts->tv_nsec + (uint64_t)ms * 1000000u;
    ts->tv_sec += (time_t)(ns / 1000000000u);
    ts->tv_nsec = (long)(ns % 1000000000u);
}

void sleep_us(unsigned us)
{
    pthread_mutex_t m;
    pthread_cond_t c;
    pthread_mutex_init(&m, NULL);
    pthread_cond_init(&c, NULL);
    uint64_t end = now_ns() + (uint64_t)us * 1000u;
    struct timespec ts;
    ts.tv_sec = (time_t)(end / 1000000000u);
    ts.tv_nsec = (long)(end % 1000000000u);
    pthread_mutex_lock(&m);
    while (now_ns() < end && pthread_cond_timedwait(&c, &m, &ts) == 0) {
    }
    pthread_mutex_unlock(&m);
    pthread_cond_destroy(&c);
    pthread_mutex_destroy(&m);
}

void spin_lock_init(spinlock_t *l)
{
    atomic_flag_clear(&l->flag);
}

void spin_lock(spinlock_t *l)
{
    unsigned spins = 0;
    while (atomic_flag_test_and_set_explicit(&l->flag, memory_order_acquire)) {
        if (++spins % 2000u == 0) {
            sched_yield(); /* user-space courtesy; a kernel spinlock never yields */
        }
    }
}

void spin_unlock(spinlock_t *l)
{
    atomic_flag_clear_explicit(&l->flag, memory_order_release);
}

void init_waitqueue_head(wait_queue_head_t *wq)
{
    pthread_mutex_init(&wq->lock, NULL);
    pthread_cond_init(&wq->cv, NULL);
}

void destroy_waitqueue_head(wait_queue_head_t *wq)
{
    pthread_cond_destroy(&wq->cv);
    pthread_mutex_destroy(&wq->lock);
}

void wake_up(wait_queue_head_t *wq)
{
    pthread_mutex_lock(&wq->lock); /* take the lock so the waiter is either before its check or already asleep */
    pthread_cond_broadcast(&wq->cv);
    pthread_mutex_unlock(&wq->lock);
}

static atomic_int g_threads_alive;

int kthread_run(pthread_t *t, void *(*fn)(void *), void *arg)
{
    int rc = pthread_create(t, NULL, fn, arg);
    if (rc == 0) {
        atomic_fetch_add(&g_threads_alive, 1);
    }
    return rc;
}

void kthread_stop(pthread_t t)
{
    if (pthread_join(t, NULL) == 0) {
        atomic_fetch_sub(&g_threads_alive, 1);
    }
}

int kthreads_alive(void)
{
    return atomic_load(&g_threads_alive);
}
