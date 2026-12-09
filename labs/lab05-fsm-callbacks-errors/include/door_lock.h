#ifndef DOOR_LOCK_H
#define DOOR_LOCK_H

#include <stdbool.h>

#include "fsm.h"

#define MOTOR_DONE_TICKS 3u /* max ticks the bolt motor may take before we call it stalled */

typedef enum { DL_LOCKED, DL_UNLOCKING, DL_UNLOCKED, DL_LOCKING, DL_FAULT, DL_STATE_COUNT } dl_state_t;

typedef enum {
    EV_CODE_OK,
    EV_CODE_BAD,
    EV_BOLT_DONE,
    EV_DOOR_OPEN,
    EV_DOOR_CLOSED,
    EV_TIMEOUT,
    EV_RESET,
    EV_COUNT
} dl_event_t;

/* "Hardware" and bookkeeping behind the action callbacks. */
typedef struct {
    bool bolt_locked;
    bool alarm_on;
    bool door_open;
    bool motor_fault;   /* fault injection */
    unsigned bad_codes;
} door_lock_t;

void door_lock_init(door_lock_t *dl);
fsm_cfg_t door_lock_make_cfg(door_lock_t *dl);
unsigned door_lock_table_bytes(void);

#endif
