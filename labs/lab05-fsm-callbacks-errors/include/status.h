#ifndef STATUS_H
#define STATUS_H

/* Convention: every function returns status_t. 0 = success, negative = error.
 * Results come back through out-parameters, never through the return value. */
typedef enum {
    ST_OK = 0,
    ST_ERR_INVAL = -1,    /* bad argument: caller bug or corrupted data */
    ST_ERR_FULL = -2,     /* queue full, event dropped */
    ST_ERR_EMPTY = -3,    /* nothing to do (not really a failure) */
    ST_ERR_ILLEGAL = -4,  /* event not allowed in the current state */
    ST_ERR_TIMEOUT = -5,  /* state timeout or watchdog expiry */
    ST_ERR_HW = -6,       /* peripheral reported a failure */
    ST_ERR_CORRUPT = -7,  /* internal invariant broken (e.g. bit flip) */
    ST_ERR_DENIED = -8,   /* soft refusal: stay in state, not a fault */
    ST_ERR_LOCKOUT = -9   /* too many bad attempts: escalate to safe state */
} status_t;

const char *status_str(status_t st);

#endif
