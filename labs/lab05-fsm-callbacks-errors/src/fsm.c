#include "fsm.h"

#include <stdio.h>

const char *status_str(status_t st)
{
    switch (st) {
    case ST_OK: return "OK";
    case ST_ERR_INVAL: return "ERR_INVAL";
    case ST_ERR_FULL: return "ERR_FULL";
    case ST_ERR_EMPTY: return "ERR_EMPTY";
    case ST_ERR_ILLEGAL: return "ERR_ILLEGAL";
    case ST_ERR_TIMEOUT: return "ERR_TIMEOUT";
    case ST_ERR_HW: return "ERR_HW";
    case ST_ERR_CORRUPT: return "ERR_CORRUPT";
    case ST_ERR_DENIED: return "ERR_DENIED";
    case ST_ERR_LOCKOUT: return "ERR_LOCKOUT";
    }
    return "ERR_UNKNOWN";
}

static const char *name_of(const char *const *names, unsigned n, unsigned i)
{
    return (names != NULL && i < n) ? names[i] : "?";
}

const char *fsm_state_name(const fsm_t *f)
{
    return name_of(f->cfg->state_names, f->cfg->n_states, f->state);
}

static void enter_state(fsm_t *f, uint8_t s)
{
    f->state = s;
    f->state_age = 0;
}

status_t fsm_init(fsm_t *f, const fsm_cfg_t *cfg)
{
    if (f == NULL || cfg == NULL || cfg->table == NULL || cfg->n_states == 0 || cfg->n_events == 0 ||
        cfg->initial_state >= cfg->n_states || cfg->safe_state >= cfg->n_states ||
        cfg->timeout_event >= cfg->n_events || cfg->wdt_limit == 0) {
        return ST_ERR_INVAL;
    }
    *f = (fsm_t){ .cfg = cfg, .state = cfg->initial_state };
    return ST_OK;
}

void fsm_force_safe(fsm_t *f, status_t cause)
{
    const fsm_cfg_t *c = f->cfg;
    printf("  [fsm] FORCE SAFE (%s): %s -> %s\n", status_str(cause), fsm_state_name(f),
           name_of(c->state_names, c->n_states, c->safe_state));
    enter_state(f, c->safe_state);
    f->wdt = 0;
    f->stats.forced_safe++;
    if (c->on_safe != NULL) {
        c->on_safe(c->ctx, cause);
    }
}

status_t fsm_post(fsm_t *f, uint8_t event_id, int32_t arg)
{
    if (f == NULL || event_id >= f->cfg->n_events) {
        return ST_ERR_INVAL; /* runtime input from the outside world: reject, do not assert */
    }
    if (f->head - f->tail >= FSM_QUEUE_SIZE) {
        f->stats.dropped++; /* drop the newest event, keep ordering of what is queued */
        return ST_ERR_FULL;
    }
    f->queue[f->head % FSM_QUEUE_SIZE] = (fsm_event_t){ .id = event_id, .arg = arg };
    f->head++;
    return ST_OK;
}

status_t fsm_dispatch_one(fsm_t *f)
{
    if (f == NULL) {
        return ST_ERR_INVAL;
    }
    if (f->head == f->tail) {
        return ST_ERR_EMPTY;
    }
    const fsm_cfg_t *c = f->cfg;
    fsm_event_t ev = f->queue[f->tail % FSM_QUEUE_SIZE];
    f->tail++;
    f->stats.dispatched++;

    /* State lives in RAM and can be corrupted (bit flip, stray write): range check before indexing. */
    if (f->state >= c->n_states) {
        fsm_force_safe(f, ST_ERR_CORRUPT);
        return ST_ERR_CORRUPT;
    }
    const fsm_trans_t *t = &c->table[(unsigned)f->state * c->n_events + ev.id];
    const char *sname = fsm_state_name(f);
    const char *ename = name_of(c->event_names, c->n_events, ev.id);

    if (!t->valid) {
        f->stats.illegal++;
        printf("  [fsm] ILLEGAL %s in %s (ignored)\n", ename, sname);
        return ST_ERR_ILLEGAL;
    }
    status_t rc = (t->action != NULL) ? t->action(c->ctx, &ev) : ST_OK;
    if (rc == ST_OK) {
        printf("  [fsm] %-12s %-10s -> %s\n", ename, sname, name_of(c->state_names, c->n_states, t->next));
        enter_state(f, t->next);
    } else if (rc == ST_ERR_DENIED) {
        printf("  [fsm] %-12s %-10s denied, stay\n", ename, sname);
    } else {
        f->stats.action_errors++;
        printf("  [fsm] action failed on %s in %s: %s\n", ename, sname, status_str(rc));
        fsm_force_safe(f, rc);
    }
    return rc;
}

status_t fsm_run(fsm_t *f)
{
    if (f == NULL) {
        return ST_ERR_INVAL;
    }
    f->wdt = 0; /* kick: only a live main loop gets here */
    status_t worst = ST_OK;
    while (f->head != f->tail) {
        status_t rc = fsm_dispatch_one(f);
        if (rc != ST_OK && worst == ST_OK) {
            worst = rc;
        }
    }
    return worst;
}

void fsm_tick(fsm_t *f)
{
    const fsm_cfg_t *c = f->cfg;
    if (++f->wdt >= c->wdt_limit) {
        fsm_force_safe(f, ST_ERR_TIMEOUT); /* main loop is stuck: bypass the queue entirely */
        return;
    }
    if (f->state >= c->n_states) {
        return; /* corrupted state is handled at the next dispatch */
    }
    uint8_t limit = (c->state_timeout != NULL) ? c->state_timeout[f->state] : 0;
    if (limit != 0 && ++f->state_age >= limit) {
        f->state_age = 0;
        if (fsm_post(f, c->timeout_event, 0) != ST_OK) {
            fsm_force_safe(f, ST_ERR_FULL); /* cannot even report the timeout: fail safe */
        }
    }
}
