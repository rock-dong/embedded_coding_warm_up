# Embedded C / C++ Labs

Ten CMake labs for embedded interview practice. All build on Windows with MinGW-w64 GCC, CMake and Ninja, and debug with GDB in VS Code. The Linux-driver labs are user-space simulations of the kernel API shape (no kernel headers needed).

| # | Lab | Type | Focus |
|---|-----|------|-------|
| 1 | [lab01-bits-registers](lab01-bits-registers) | C | bit ops, `volatile`, register fields, signed/unsigned traps |
| 2 | [lab02-memory-layout](lab02-memory-layout) | C | alignment, padding, stack/heap/static, byte inspection |
| 3 | [lab03-static-pool-allocator](lab03-static-pool-allocator) | C | fixed-block pool, canaries, no runtime `malloc` |
| 4 | [lab04-ring-buffer-spsc](lab04-ring-buffer-spsc) | C | UART ring buffer, C11 atomic SPSC |
| 5 | [lab05-fsm-callbacks-errors](lab05-fsm-callbacks-errors) | C | table-driven FSM, error codes, watchdog |
| 6 | [lab06-sim-char-driver](lab06-sim-char-driver) | Linux driver (sim) | `file_operations`, `container_of`, `list_head`, error unwind |
| 7 | [lab07-sim-irq-workqueue](lab07-sim-irq-workqueue) | Linux driver (sim) | top/bottom half, workqueue, spinlock/mutex, wait queue |
| 8 | [lab08-cpp-raii-embedded](lab08-cpp-raii-embedded) | C++ | RAII, `unique_ptr` deleters, `constexpr`, placement new, zero-heap |
| 9 | [lab09-cpp-threads-sync](lab09-cpp-threads-sync) | C++ | threads, mutex, condvar, thread pool, deadlock, atomics |
| 10 | [lab10-performance-cache](lab10-performance-cache) | C/C++ | benchmarking, cache locality, AoS vs SoA, `-O` levels |

## Repository root
The repository root is `D:\EmbeddedCCPlusPractise`, the folder that contains the top-level `CMakeLists.txt`, `CMakePresets.json`, `cmake\`, `labs\` and `build\` (created on first configure). Run every `cmake` command from there, not from inside a lab folder.

## Build and run
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug                 # all labs
cmake --build --preset debug --target lab01_bits_registers
.\build\debug\labs\lab01-bits-registers\lab01_bits_registers.exe
```
Release (`-O2`) build for performance comparison: `cmake --preset release` then `cmake --build --preset release`.

## Debug in VS Code Insiders
1. Open `EmbeddedCCPlusPractise.code-workspace` in a normal window.
2. `Ctrl+Shift+P` -> **CMake: Select Configure Preset** -> `debug`.
3. `Ctrl+Shift+P` -> **CMake: Set Build and Launch/Debug Target** -> pick the lab.
4. Set a breakpoint and press F5, then choose **Debug CMake lab target (gdb)**.

Do not use the editor's **Debug C/C++ File** button for the labs: it compiles only the open file and ignores CMake.

Full guide with screenshots, watch expressions and troubleshooting: [docs/debugging-guide.md](../docs/debugging-guide.md).

Target names are the folder name with underscores and no dash, for example `lab06_sim_char_driver`.

## Recurring interview themes
- **Stability:** undefined behaviour, error-code discipline, cleanup on every failure path, races and deadlocks, watchdog and fail-safe states.
- **Memory:** layout and alignment, no runtime heap, pools, leak and overflow detection, RAII.
- **Performance:** measure before optimizing, cache locality, lock-free vs locked, interrupt latency.
