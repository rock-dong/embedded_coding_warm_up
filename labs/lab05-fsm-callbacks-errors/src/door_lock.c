#include "door_lock.h"

#include <stdio.h>

#define RELOCK_TICKS 5u

static status_t motor_drive(door_lock_t *dl, bool lock)
{
    if (dl->motor_fault) {
        return ST_ERR_HW;
    }
    printf("    (motor driving bolt to %s)\n", lock ? "LOCKED" : "UNLOCKED");
    return ST_OK;
}

static status_t act_start_unlock(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    door_lock_t *dl = ctx;
    dl->bad_codes = 0;
    return motor_drive(dl, false);
}

static status_t act_bolt_unlocked(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    ((door_lock_t *)ctx)->bolt_locked = false;
    return ST_OK;
}

static status_t act_bolt_locked(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    ((door_lock_t *)ctx)->bolt_locked = true;
    return ST_OK;
}

static status_t act_bad_code(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    door_lock_t *dl = ctx;
    dl->bad_codes++;
    return (dl->bad_codes >= 3u) ? ST_ERR_LOCKOUT : ST_ERR_DENIED;
}

static status_t act_door_open(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    ((door_lock_t *)ctx)->door_open = true;
    return ST_OK;
}

static status_t act_forced_entry(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    door_lock_t *dl = ctx;
    dl->door_open = true;
    dl->alarm_on = true;
    return ST_OK;
}

static status_t start_lock(door_lock_t *dl)
{
    if (dl->door_open) {
        return ST_ERR_DENIED; /* never throw the bolt into an open door */
    }
    return motor_drive(dl, true);
}

static status_t act_relock_timeout(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    return start_lock(ctx);
}

static status_t act_door_closed(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    door_lock_t *dl = ctx;
    dl->door_open = false;
    return start_lock(dl);
}

static status_t act_motor_stall(void *ctx, const fsm_event_t *ev)
{
    (void)ctx;
    (void)ev;
    return ST_ERR_TIMEOUT; /* no BOLT_DONE in time: the FSM forces the safe state */
}

static status_t act_self_test(void *ctx, const fsm_event_t *ev)
{
    (void)ev;
    door_lock_t *dl = ctx;
    if (dl->motor_fault) {
        return ST_ERR_HW;
    }
    dl->alarm_on = false;
    dl->bad_codes = 0;
    return ST_OK;
}

/* Safe state = bolt locked + alarm. Must not allocate, block or fail. */
static void on_safe(void *ctx, status_t cause)
{
    door_lock_t *dl = ctx;
    dl->bolt_locked = true;
    dl->alarm_on = true;
    printf("    (SAFE: bolt locked, alarm on, cause %s)\n", status_str(cause));
}

/* Rows = states, columns = events. Missing cells are ILLEGAL by zero-init. */
static const fsm_trans_t k_table[DL_STATE_COUNT][EV_COUNT] = {
    [DL_LOCKED] = {
        [EV_CODE_OK] = FSM_TRANS(act_start_unlock, DL_UNLOCKING),
        [EV_CODE_BAD] = FSM_TRANS(act_bad_code, DL_LOCKED),
        [EV_DOOR_OPEN] = FSM_TRANS(act_forced_entry, DL_FAULT),
        [EV_RESET] = FSM_TRANS(NULL, DL_LOCKED),
    },
    [DL_UNLOCKING] = {
        [EV_BOLT_DONE] = FSM_TRANS(act_bolt_unlocked, DL_UNLOCKED),
        [EV_TIMEOUT] = FSM_TRANS(act_motor_stall, DL_FAULT),
    },
    [DL_UNLOCKED] = {
        [EV_DOOR_OPEN] = FSM_TRANS(act_door_open, DL_UNLOCKED),
        [EV_DOOR_CLOSED] = FSM_TRANS(act_door_closed, DL_LOCKING),
        [EV_TIMEOUT] = FSM_TRANS(act_relock_timeout, DL_LOCKING),
    },
    [DL_LOCKING] = {
        [EV_BOLT_DONE] = FSM_TRANS(act_bolt_locked, DL_LOCKED),
        [EV_TIMEOUT] = FSM_TRANS(act_motor_stall, DL_FAULT),
    },
    [DL_FAULT] = {
        [EV_BOLT_DONE] = FSM_TRANS(NULL, DL_FAULT),
        [EV_RESET] = FSM_TRANS(act_self_test, DL_LOCKED),
    },
};

static const uint8_t k_timeouts[DL_STATE_COUNT] = {
    [DL_UNLOCKING] = MOTOR_DONE_TICKS,
    [DL_UNLOCKED] = RELOCK_TICKS,
    [DL_LOCKING] = MOTOR_DONE_TICKS,
};

static const char *const k_state_names[DL_STATE_COUNT] = {
    "LOCKED", "UNLOCKING", "UNLOCKED", "LOCKING", "FAULT"
};
static const char *const k_event_names[EV_COUNT] = {
    "CODE_OK", "CODE_BAD", "BOLT_DONE", "DOOR_OPEN", "DOOR_CLOSED", "TIMEOUT", "RESET"
};

_Static_assert(sizeof k_table / sizeof k_table[0] == DL_STATE_COUNT, "table rows must match state enum");
_Static_assert(sizeof k_table[0] / sizeof k_table[0][0] == EV_COUNT, "table cols must match event enum");

void door_lock_init(door_lock_t *dl)
{
    *dl = (door_lock_t){ .bolt_locked = true };
}

fsm_cfg_t door_lock_make_cfg(door_lock_t *dl)
{
    return (fsm_cfg_t){
        .table = &k_table[0][0],
        .state_timeout = k_timeouts,
        .state_names = k_state_names,
        .event_names = k_event_names,
        .n_states = DL_STATE_COUNT,
        .n_events = EV_COUNT,
        .initial_state = DL_LOCKED,
        .safe_state = DL_FAULT,
        .timeout_event = EV_TIMEOUT,
        .wdt_limit = 4,
        .on_safe = on_safe,
        .ctx = dl,
    };
}

unsigned door_lock_table_bytes(void)
{
    return (unsigned)sizeof k_table;
}
