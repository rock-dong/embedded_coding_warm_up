# Lab 07 - Simulated IRQ, workqueue, wait queue and locks

**Theme:** stability (data races, shutdown without leaks), performance (ISR latency, lock cost), memory (static storage, lock-free ring, nothing allocated in the interrupt path).
This is a **user-space simulation** with pthreads and C11 atomics; it uses no kernel headers.

## Goals
- Split interrupt work: the **top half** only reads the "hardware" register, pushes a sample into a ring and schedules work; the **bottom half** (workqueue worker thread) does the heavy processing.
- Use `request_irq` / `free_irq` style registration and a `queue_work` / `INIT_WORK` / `container_of` workqueue.
- Understand that `queue_work` coalesces: a work item that is already pending is not queued twice, so the bottom half must drain *everything* in the ring.
- Block and wake with a wait queue (`wait_event` / `wake_up`) without lost wake-ups.
- See a real data race first (unprotected counter), then fix it with a spinlock, a mutex and an atomic, and compare their cost.
- Measure latency: hardware raise -> top half starts -> bottom half done.
- Shut down cleanly: stop the source, `free_irq`, flush, join the worker. The program counts threads created and joined.

## Files
- `include/ksync.h`, `src/ksync.c`: clock, `sleep_us`, `spinlock_t` (`atomic_flag`), wait queue, thread wrappers that count live threads.
- `include/workqueue.h`, `src/workqueue.c`: worker thread + FIFO of `work_struct`, `queue_work`, `flush_workqueue`, `destroy_workqueue`. Storage is owned by the caller (no heap).
- `include/irq_sim.h`, `src/irq_sim.c`: IRQ registry, the simulated device/interrupt-controller thread, lock-free SPSC `irq_ring`.
- `src/main.c`: race demo, then the sensor device (ISR, bottom half) and the checks.

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab07_sim_irq_workqueue
.\build\debug\labs\lab07-sim-irq-workqueue\lab07_sim_irq_workqueue.exe
```
In VS Code: select the `lab07_sim_irq_workqueue` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Try a breakpoint in `sensor_isr` and `sensor_bh` and look at the *Threads* view; watch `g_sensor.ring.head`, `g_sensor.ring.tail`, `g_sensor.work.pending`.

## Things to notice
- The unprotected counter result changes from run to run. `volatile` does not make `++` atomic. The three fixed versions always give the exact value, at different cost.
- The spinlock here is user space: unlike `spin_lock` in the kernel it does not disable preemption, so a preempted holder makes the others spin for a whole time slice. It only suits very short critical sections; the sim calls `sched_yield` every so often, a kernel spinlock never would.
- The top half does not call `printf`, `malloc` or anything that can sleep. A full ring means a counted drop, never a wait.
- `pending` is cleared *before* the work function runs, so an interrupt that arrives during processing queues the work again and nothing is lost.
- Wait-queue conditions are tested while holding the lock; `wake_up` takes the same lock.
- The latency numbers come from a debug build on a general-purpose OS, not a real-time system; the point is the shape (top half is fast, bottom half includes queueing + processing).

## Exercises (TODO)
1. Make the bottom half slower (more `heavy_filter` iterations) until the ring overflows and `dropped` becomes non-zero. What are the options: bigger ring, faster bottom half, more interrupt coalescing, or hardware FIFO?
2. Add a second work item with a delay (`queue_delayed_work`) driven by a timer.
3. Replace the ring with a mutex-protected queue and compare top-half latency.
4. Add `disable_irq` / `enable_irq` and a `spin_lock_irqsave`-like helper that blocks the dispatcher.
5. Run the race demo with `-O2` (Release preset) and compare the unprotected result.

## Interview questions
- Why split an interrupt handler into top and bottom halves? What may not be done in the top half?
- Tasklet vs softirq vs workqueue vs threaded IRQ: which can sleep?
- `spin_lock` vs `mutex`: when to use each, and why can a mutex not be taken in an ISR?
- Why must `spin_lock_irqsave` be used if an ISR also takes the lock?
- What is a lost wake-up and how does the condition-variable pattern avoid it?
- Why is `volatile` not a replacement for atomics or locks? What memory ordering did the ring use and why?
- What dominates interrupt latency (masking, other ISRs, scheduling, cache misses)?
- How do you shut down a worker thread without losing queued work or leaking the thread?
