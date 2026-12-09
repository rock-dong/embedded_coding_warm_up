# Lab 04 - Ring buffer and SPSC queue

**Theme:** stability (overflow policy, concurrency), memory (static, power-of-two), performance (O(1), bulk copy, no locks).

## Goals
- Build a UART-style byte ring buffer with power-of-two capacity and mask indexing.
- Use free-running `head`/`tail` counters so full and empty are distinguishable without wasting a slot.
- Choose and document an overflow policy: reject new data or overwrite the oldest.
- Do bulk read/write with wraparound using at most two `memcpy` calls.
- Make a lock-free single-producer/single-consumer queue with C11 `<stdatomic.h>` (release/acquire).
- Verify 1,000,000 bytes cross two threads without loss or reordering.

## Files
- `include/ringbuf.h`, `src/ringbuf.c`: single-context ring buffer with `RB_REJECT` / `RB_OVERWRITE`.
- `include/spsc.h`, `src/spsc.c`: atomic SPSC byte queue (reject-only, cache-line-separated indices).
- `src/main.c`: four demos (basic/full/empty, policies, bulk wrap, two-thread verification with `pthread`).

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab04_ring_buffer_spsc
.\build\debug\labs\lab04-ring-buffer-spsc\lab04_ring_buffer_spsc.exe
```
In VS Code: select the `lab04_ring_buffer_spsc` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Try watching `rb.head`, `rb.tail`, `rb.head & rb.mask`, and `*rb.buf@8` while stepping through `demo_basic`.
The thread demo needs a MinGW-w64 toolchain with POSIX threads (`find_package(Threads)` links it).

## Exercises (TODO)
1. Add `rb_peek` and `rb_discard(n)` to parse a frame without consuming it until it is complete.
2. Add a high-water mark to `rb_t` and print it after the overwrite demo.
3. Simulate a UART RX ISR calling `spsc_write` and `main` draining with `spsc_read`; what must be `volatile`/atomic?
4. Change `memory_order_acquire/release` to `memory_order_relaxed` and reason about what could break on ARM.
5. Remove the `alignas(64)` separation and measure throughput; explain false sharing.
6. Add a DMA-style zero-copy API: `spsc_write_acquire(&ptr, &len)` / `spsc_write_commit(n)` returning contiguous space.

## Interview questions
- Why a power-of-two capacity? What replaces `%` and what is the catch when the buffer is not a power of two?
- How do you tell full from empty? Compare free-running counters, "waste one slot", and a separate count/flag.
- Why do free-running `size_t` counters still work when they wrap around?
- Reject vs overwrite: which suits UART commands, which suits logging, and what do you count?
- Why is a plain ring buffer unsafe between an ISR and `main`, and what makes the SPSC variant safe?
- What do acquire and release guarantee? Why is `volatile` not a substitute?
- Why can only the producer write `head` and only the consumer write `tail`?
- What is false sharing and how does `alignas(64)` help?
- Why is overwrite-oldest incompatible with a lock-free SPSC design?
- How do you handle the wrap point in a bulk copy or DMA transfer?
