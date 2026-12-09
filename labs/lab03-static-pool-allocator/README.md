# Lab 03 - Static pool allocator

**Theme:** memory (no heap, no fragmentation), stability (canaries, misuse detection), performance (O(1), deterministic).

## Goals
- Build a fixed-block pool over a static array: `pool_init`, `pool_alloc`, `pool_free`.
- Use an intrusive free list (the link is stored inside the free block).
- Keep every payload aligned (`POOL_ALIGN`) by sizing the slot stride.
- Add front/rear canaries and a state tag to detect double free, invalid pointers, overflow and underrun.
- Track statistics: in use, high-water mark, allocation failures, free errors.
- Handle exhaustion explicitly and compare latency with `malloc`.

## Files
- `include/pool.h`, `src/pool.c`: the allocator (slot layout is documented in the header).
- `src/main.c`: four demos (basic use, exhaustion, misuse detection, pool-vs-malloc timing).

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab03_static_pool_allocator
.\build\debug\labs\lab03-static-pool-allocator\lab03_static_pool_allocator.exe
```
In VS Code: select the `lab03_static_pool_allocator` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Try watching `g_pool`, `g_pool.free_head`, and the Memory view at `g_storage` to see tags (`0xA110CA7E` / `0xF4EEF4EE`), canaries and the `0xDD` poison.

## Exercises (TODO)
1. Add `pool_alloc_zeroed` and discuss why it is still O(block_size), not O(1).
2. Replace pointer links with 16-bit indices to halve the link size, and add the `pool_free` index check.
3. Make the pool interrupt-safe: wrap the free-list update in a critical section hook (`pool_lock/unlock`).
4. Add a `POOL_DEBUG` macro that compiles out guards and poison for release builds; measure the speed difference.
5. Support several pools (e.g. 32, 128, 512 bytes) and a `size -> pool` router with a fallback policy.
6. Record the caller (`__FILE__`/`__LINE__` or return address) per allocation to find leaks.

## Interview questions
- Why use a pool instead of `malloc` in firmware? (determinism, fragmentation, failure mode, no heap)
- How does an intrusive free list work, and why does the block need to be at least pointer-sized?
- How do you guarantee payload alignment? What does `stride` have to be a multiple of?
- How do canaries detect overflow, and what can they NOT catch (reads, writes that skip the canary)?
- How can you distinguish a double free from a free of a never-allocated pointer?
- What should happen on exhaustion: return `NULL`, assert, or reset? Who decides?
- Why is the high-water mark useful when sizing the pool?
- Why does freeing in LIFO order not matter for a pool but matters for fragmentation in a heap?
- Is this allocator safe to call from an ISR and the main loop? What is needed?
