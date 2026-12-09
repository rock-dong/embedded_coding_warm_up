#include <assert.h>
#include <stdio.h>

#include "door_lock.h"

static int g_failures;

static void expect_state(const fsm_t *f, dl_state_t want)
{
    bool ok = (f->state == want);
    printf("  check: state %s -> %s\n", fsm_state_name(f), ok ? "ok" : "MISMATCH");
    if (!ok) {
        g_failures++;
    }
}

static void expect_status(status_t got, status_t want)
{
    bool ok = (got == want);
    printf("  check: status %s -> %s\n", status_str(got), ok ? "ok" : "MISMATCH");
    if (!ok) {
        g_failures++;
    }
}

static void send(fsm_t *f, dl_event_t ev)
{
    status_t rc = fsm_post(f, (uint8_t)ev, 0);
    if (rc != ST_OK) {
        printf("  post failed: %s\n", status_str(rc));
        return;
    }
    (void)fsm_run(f);
}

/* A healthy main loop: tick, then service the queue (which kicks the watchdog). */
static void run_ticks(fsm_t *f, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        fsm_tick(f);
        (void)fsm_run(f);
    }
}

int main(void)
{
    door_lock_t dl;
    fsm_t fsm;
    door_lock_init(&dl);
    fsm_cfg_t cfg = door_lock_make_cfg(&dl);
    if (fsm_init(&fsm, &cfg) != ST_OK) {
        return 1;
    }
    printf("Lab 05: table-driven FSM (door lock)\n");
    printf("table = %u bytes const (flash), fsm_t = %zu bytes RAM, no malloc, dispatch O(1)\n",
           door_lock_table_bytes(), sizeof fsm);

    printf("\n[1] normal cycle, door opened and relock deferred\n");
    send(&fsm, EV_CODE_OK);
    send(&fsm, EV_BOLT_DONE);
    send(&fsm, EV_DOOR_OPEN);
    run_ticks(&fsm, 5); /* auto-relock timer fires but door is open -> DENIED */
    expect_state(&fsm, DL_UNLOCKED);
    send(&fsm, EV_DOOR_CLOSED);
    send(&fsm, EV_BOLT_DONE);
    expect_state(&fsm, DL_LOCKED);

    printf("\n[2] illegal transitions and bad input\n");
    send(&fsm, EV_BOLT_DONE); /* nobody asked the motor to move */
    expect_state(&fsm, DL_LOCKED);
    expect_status(fsm_post(&fsm, 200, 0), ST_ERR_INVAL);
    expect_status(fsm_post(NULL, EV_RESET, 0), ST_ERR_INVAL);

    printf("\n[3] event queue overflow (ISR burst), newest events dropped\n");
    status_t rc = ST_OK;
    for (unsigned i = 0; i < FSM_QUEUE_SIZE + 2u; i++) {
        rc = fsm_post(&fsm, EV_RESET, 0);
    }
    expect_status(rc, ST_ERR_FULL);
    (void)fsm_run(&fsm);
    printf("  dropped so far: %u\n", fsm.stats.dropped);

    printf("\n[4] motor stalls: no BOLT_DONE -> state timeout -> safe state -> recovery\n");
    send(&fsm, EV_CODE_OK);
    run_ticks(&fsm, MOTOR_DONE_TICKS);
    expect_state(&fsm, DL_FAULT);
    send(&fsm, EV_CODE_OK); /* refused while faulted */
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_LOCKED);

    printf("\n[5] hardware fault injected: action error forces safe state, reset fails until fixed\n");
    dl.motor_fault = true;
    send(&fsm, EV_CODE_OK);
    expect_state(&fsm, DL_FAULT);
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_FAULT);
    dl.motor_fault = false;
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_LOCKED);

    printf("\n[6] three bad codes -> lockout escalates to safe state\n");
    send(&fsm, EV_CODE_BAD);
    send(&fsm, EV_CODE_BAD);
    expect_state(&fsm, DL_LOCKED);
    send(&fsm, EV_CODE_BAD);
    expect_state(&fsm, DL_FAULT);
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_LOCKED);

    printf("\n[7] watchdog: main loop hangs (no fsm_run), tick alone forces safe state\n");
    send(&fsm, EV_CODE_OK);
    for (unsigned i = 0; i < cfg.wdt_limit; i++) {
        fsm_tick(&fsm);
    }
    expect_state(&fsm, DL_FAULT);
    (void)fsm_run(&fsm); /* loop wakes up: stale TIMEOUT is illegal in FAULT, discarded */
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_LOCKED);

    printf("\n[8] state variable corrupted at run time -> recover, do not index the table\n");
    fsm.state = 0xA5;
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_FAULT);
    send(&fsm, EV_RESET);
    expect_state(&fsm, DL_LOCKED);

    printf("\nstats: dispatched=%u illegal=%u dropped=%u action_errors=%u forced_safe=%u\n",
           fsm.stats.dispatched, fsm.stats.illegal, fsm.stats.dropped, fsm.stats.action_errors,
           fsm.stats.forced_safe);
    assert(fsm.stats.dispatched > 0); /* programmer-contract check: compiled out with NDEBUG */
    printf("%s (%d failed checks)\n", g_failures == 0 ? "ALL OK" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
