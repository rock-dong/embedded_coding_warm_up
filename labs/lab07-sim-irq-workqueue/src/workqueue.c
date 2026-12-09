#include "workqueue.h"

static void *worker_main(void *arg)
{
    struct workqueue_struct *wq = arg;
    pthread_mutex_lock(&wq->wait.lock);
    for (;;) {
        while (wq->head == NULL && !wq->stopping) {
            pthread_cond_wait(&wq->wait.cv, &wq->wait.lock);
        }
        if (wq->head == NULL) {
            break; /* stopping and fully drained */
        }
        struct work_struct *w = wq->head;
        wq->head = w->next;
        if (wq->head == NULL) {
            wq->tail = NULL;
        }
        wq->busy = true;
        pthread_mutex_unlock(&wq->wait.lock);

        /* Clear pending BEFORE running so the handler can be queued again while it runs. */
        atomic_store(&w->pending, false);
        w->func(w);

        pthread_mutex_lock(&wq->wait.lock);
        wq->busy = false;
        wq->executed++;
        pthread_cond_broadcast(&wq->wait.cv); /* wakes flush_workqueue() */
    }
    pthread_mutex_unlock(&wq->wait.lock);
    return NULL;
}

int create_workqueue(struct workqueue_struct *wq, const char *name)
{
    wq->head = wq->tail = NULL;
    wq->busy = false;
    wq->stopping = false;
    wq->executed = 0;
    wq->name = name;
    init_waitqueue_head(&wq->wait);
    int rc = kthread_run(&wq->thread, worker_main, wq);
    if (rc != 0) {
        destroy_waitqueue_head(&wq->wait);
        return -rc;
    }
    return 0;
}

bool queue_work(struct workqueue_struct *wq, struct work_struct *work)
{
    if (atomic_exchange(&work->pending, true)) {
        return false;
    }
    /* Linux uses an IRQ-safe spinlock here; a short mutex stands in for it in this simulation. */
    pthread_mutex_lock(&wq->wait.lock);
    work->next = NULL;
    if (wq->tail != NULL) {
        wq->tail->next = work;
    } else {
        wq->head = work;
    }
    wq->tail = work;
    pthread_cond_signal(&wq->wait.cv);
    pthread_mutex_unlock(&wq->wait.lock);
    return true;
}

void flush_workqueue(struct workqueue_struct *wq)
{
    wait_event(&wq->wait, wq->head == NULL && !wq->busy);
}

void destroy_workqueue(struct workqueue_struct *wq)
{
    pthread_mutex_lock(&wq->wait.lock);
    wq->stopping = true;
    pthread_cond_broadcast(&wq->wait.cv);
    pthread_mutex_unlock(&wq->wait.lock);
    kthread_stop(wq->thread);
    destroy_waitqueue_head(&wq->wait);
}
