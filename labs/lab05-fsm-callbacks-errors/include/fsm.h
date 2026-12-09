#ifndef FSM_H
#define FSM_H

#include <stdbool.h>
#include <stdint.h>

#include "status.h"

#define FSM_QUEUE_SIZE 8u /* power of two: index = counter % size, no branch */

typedef struct {
    uint8_t id;
    int32_t arg;
} fsm_event_t;

typedef status_t (*fsm_action_fn)(void *ctx, const fsm_event_t *ev);
typedef void (*fsm_safe_hook_fn)(void *ctx, status_t cause);

/* One cell of the state x event table. A zero-initialised cell is ILLEGAL. */
typedef struct {
    fsm_action_fn action; /* NULL = nothing to do */
    uint8_t next;
    bool valid;
} fsm_trans_t;

#define FSM_TRANS(act, nxt) { .action = (act), .next = (uint8_t)(nxt), .valid = true }

typedef struct {
    const fsm_trans_t *table;       /* n_states * n_events, row = state */
    const uint8_t *state_timeout;   /* ticks per state, 0 = none */
    const char *const *state_names;
    const char *const *event_names;
    uint8_t n_states;
    uint8_t n_events;
    uint8_t initial_state;
    uint8_t safe_state;
    uint8_t timeout_event;
    uint8_t wdt_limit;              /* ticks without fsm_run() before forced safe */
    fsm_safe_hook_fn on_safe;
    void *ctx;
} fsm_cfg_t;

typedef struct {
    unsigned dispatched, illegal, dropped, action_errors, forced_safe;
} fsm_stats_t;

typedef struct {
    const fsm_cfg_t *cfg;
    uint8_t state;
    uint8_t state_age;
    uint8_t wdt;
    fsm_event_t queue[FSM_QUEUE_SIZE];
    uint32_t head; /* free-running counters; head - tail = fill level */
    uint32_t tail;
    fsm_stats_t stats;
} fsm_t;

status_t fsm_init(fsm_t *f, const fsm_cfg_t *cfg);
status_t fsm_post(fsm_t *f, uint8_t event_id, int32_t arg); /* ISR-safe on single core if head is only written here */
status_t fsm_dispatch_one(fsm_t *f);
status_t fsm_run(fsm_t *f);   /* kicks the watchdog, drains the queue */
void fsm_tick(fsm_t *f);      /* 1 tick of simulated time */
void fsm_force_safe(fsm_t *f, status_t cause);
const char *fsm_state_name(const fsm_t *f);

#endif
