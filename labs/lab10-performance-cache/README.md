# Lab 10 - Performance and cache behaviour

**Theme:** performance (cache lines, data layout, branches, inlining), stability of measurements, memory access patterns.

## Goals
- Use a small benchmark helper: warm-up, repeated runs, report min and median, and stop the optimizer from deleting the work.
- See how memory access order (row vs column, linear vs strided, AoS vs SoA) changes run time by large factors.
- See branch prediction (sorted vs unsorted data), library `memcpy` vs a hand-written loop, call overhead (inline vs cross-file vs function pointer) and lookup table vs compute.
- Learn that the optimization level changes the answer: always measure the build you ship.

## Files
- `include/bench.hpp`: `bench()`, `clobber()` (compiler memory barrier), `do_not_optimize()`, volatile `g_sink`, `print_table()`.
- `include/kernels.h`, `src/kernels.c`: a tiny C function in a separate translation unit (cannot be inlined without LTO).
- `src/main.cpp`: seven demos; each variant of a group must return the same checksum or the program exits non-zero.

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab10_performance_cache
.\build\debug\labs\lab10-performance-cache\lab10_performance_cache.exe
```
In VS Code: select the `lab10_performance_cache` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
The program prints whether it was built optimized, then a compact table (about 3 s in debug, about 1.5 s in release).

### Compare -O0 and -O2
```powershell
cmake --preset release
cmake --build --preset release --target lab10_performance_cache
.\build\release\labs\lab10-performance-cache\lab10_performance_cache.exe
```
Debug uses `-O0 -g`, release uses `-O2`. Run both and compare the tables. Things to look for:
- Branch demo: at `-O0` sorted is ~3x faster; at `-O2` the compiler usually replaces the branch with a conditional move or SIMD and both are equal.
- Copy demo: at `-O2` the byte loop is auto-vectorized (or turned into `memcpy`), so the gap shrinks a lot.
- Call demo: at `-O0` nothing is inlined so all three variants cost the same; at `-O2` the function pointer is the slowest (indirect call, no inlining, no vectorization).
- Table demo: the table wins big, `__builtin_popcount` falls back to a library routine unless you compile with `-mpopcnt` (or a native target).
- Cache demos (2D, stride, AoS/SoA) stay slow at any `-O` level: the cost is memory traffic, not instructions.
Inspect code with `objdump -d -M intel --no-show-raw-insn <exe>` or compile one file with `g++ -O2 -S` to see why.

## Measure, don't guess
- Benchmark the optimized build that you ship, on the target hardware; a desktop CPU result does not transfer to a Cortex-M.
- Warm up first (page faults, cache, CPU frequency), repeat, and prefer **min** (least noise) plus **median** (typical); a big gap means a noisy run.
- Check that results are identical (checksums here): a benchmark that computes the wrong thing is meaningless.
- Make sure the work is not optimized away (`clobber()`, `do_not_optimize()`, a volatile sink) and that the input size matches reality (fits in cache or not).
- Change one variable at a time, and profile before optimizing: most code is not the bottleneck.

## Exercises (TODO)
1. Change the matrix size to 256x256 and 4096x4096; at which size does column-major stop being slower, and why?
2. Add a blocked (tiled) matrix transpose and compare it with the naive one.
3. Increase the stride from 16 to 1, 2, 4, 8, 16, 32, 64 and plot time per access; explain the knee at the cache line size.
4. Build with `-O3 -march=native` and `-O2 -fno-tree-vectorize` (via `CMAKE_CXX_FLAGS`) and note which demos change.
5. Add a 64 KB lookup table (for 16-bit popcount) and show when it stops beating computation.
6. Add `__builtin_expect` / `[[likely]]` to the branch kernel and compare with sorted data.
7. Add a `perf`-like counter: count loop iterations per second instead of milliseconds.

## Interview questions
- What is a cache line, and why is row-major traversal of a C array faster than column-major?
- AoS vs SoA: when is each better? (one hot field vs whole-object access, SIMD friendliness)
- What does branch misprediction cost, and how can you avoid branches (sorting, lookup, conditional move, branchless arithmetic)?
- Why can an optimizer delete a benchmark loop, and how do you prevent it?
- How much does a function call cost? What do `inline`, `static inline`, LTO and `-O2` change? Why are function pointers harder to optimize?
- Why is `memcpy` often faster than a hand-written loop? (wide loads, alignment handling, non-temporal stores, DMA on MCUs)
- Lookup table vs computation: what is the trade-off in flash, RAM and cache on a microcontroller?
- What is false sharing, and what is cache coherence cost between cores?
- How would you profile on a target without an OS (cycle counter DWT->CYCCNT, GPIO toggle with a scope)?
- Why compare min or median of several runs rather than a single run or the mean?
