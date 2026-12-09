# Lab 09 - Threads and synchronisation in C++

**Theme:** stability (races, deadlocks, clean shutdown), memory ordering, performance cost of synchronisation.

## Goals
- Build a bounded blocking queue with one mutex and two condition variables, using predicate waits.
- Shut a pipeline down cleanly with `close()` (no thread left blocked, no lost items).
- Run tasks on a fixed thread pool with back-pressure.
- See a data race, then fix it with `std::mutex` and `std::atomic`, and compare the cost of each.
- Detect a lock-order deadlock with `try_lock_for`, then fix it with `std::scoped_lock`.
- Use `memory_order_release` / `memory_order_acquire` to publish plain data safely.

## Files
- `include/blocking_queue.hpp`: `BlockingQueue<T>` (`push`, `pop`, `pop_for`, `close`).
- `include/thread_pool.hpp`: `ThreadPool` (`submit`, `wait_idle`, `shutdown`).
- `include/stopwatch.hpp`: tiny `steady_clock` timer.
- `src/main.cpp`: five demos with `[PASS]` / `[FAIL]` checks. Every wait is bounded or guaranteed to complete, so the program always terminates; exit code is non-zero on any failure.

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab09_cpp_threads_sync
.\build\debug\labs\lab09-cpp-threads-sync\lab09_cpp_threads_sync.exe
```
In VS Code: select the `lab09_cpp_threads_sync` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
In gdb use `info threads` and `thread apply all bt` to see where each thread waits. The program links `Threads::Threads` (`find_package(Threads REQUIRED)`).
Try the race demo with the release preset too: `-O2` changes both the speed and how many updates are lost.

## Notes: stability, memory, performance
- **Spurious wakeups:** `cv.wait(lk, predicate)` re-checks the condition in a loop; never use a bare `wait` after an `if`.
- **Lost wakeups:** the state change (`closed_`, queue content) is made under the mutex, so a waiter cannot miss it.
- **Memory:** the queue is bounded, so a fast producer cannot exhaust RAM; capacity is the back-pressure knob.
- **Performance:** an uncontended atomic is cheap, a contended mutex is not, and "no sharing" (local sum + one merge) beats both.
- **Never block forever:** `pop_for` and `try_lock_for` turn a hang into a detectable error.

## Exercises (TODO)
1. Replace the `std::deque` in `BlockingQueue` by a fixed ring buffer (no allocation after construction).
2. Add `try_push` / `try_pop` (non-blocking) and `push_for` (timeout).
3. Return a `std::future<T>` from `ThreadPool::submit` using `std::packaged_task`.
4. Make the race demo fail for a different reason: use a `std::atomic<int>` with `memory_order_relaxed` for a flag that publishes data and explain why that is wrong.
5. Add a lock-order rule (always lock lower address first) as an alternative to `std::scoped_lock`.
6. Show false sharing: put per-thread counters in adjacent array slots, then pad them to 64 bytes with `alignas` and time both.

## Interview questions
- Why does `condition_variable::wait` need a predicate? What is a spurious wakeup?
- Why use two condition variables (`not_empty`, `not_full`) rather than one?
- What are the four conditions for deadlock? How do lock ordering, `std::scoped_lock` and timeouts break them?
- Mutex vs atomic vs lock-free: when is each appropriate? What does an atomic read-modify-write cost?
- Explain release/acquire. What does `seq_cst` add, and when is `relaxed` safe?
- Is `volatile` a substitute for `std::atomic`? (No: no atomicity, no ordering between threads.)
- What is a data race, and why is it undefined behaviour rather than just a wrong value?
- How do you shut down a worker thread safely? Why must a `std::thread` be joined or detached before destruction?
- What is priority inversion, and how do embedded RTOS mutexes address it (priority inheritance)?
- Why is a mutex forbidden in an interrupt handler? What do you use instead (lock-free SPSC ring, deferred work)?
