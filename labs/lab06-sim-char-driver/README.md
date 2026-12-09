# Lab 06 - Simulated Linux character driver

**Theme:** driver structure (`file_operations`, registry, VFS dispatch), stability (errno returns, goto unwind, user-pointer faults), memory (no leaks on any error path).
This is a **user-space simulation** with the shape of the kernel API. It uses no kernel headers and has its own `K_E*` error numbers.

## Goals
- See how a VFS call (`open/read/write/ioctl/close`) is dispatched through `struct file_operations`.
- Register a driver by major number (`register_chrdev` / `unregister_chrdev`) and bind it to a device node.
- Use an intrusive `struct list_head` and `container_of` (built on `offsetof`) to go from a list node to its owner.
- Return `-errno` style codes: `-ENOMEM`, `-EINVAL`, `-EFAULT`, `-EBUSY`, `-ENODEV`, ...
- Never trust user pointers: `copy_to_user` / `copy_from_user` return the number of bytes NOT copied; the driver turns that into `-EFAULT`.
- Write `init` with the **goto unwind** idiom and prove with fault injection that every failure point leaves nothing behind.

## Files
- `include/kcompat.h`, `src/kcompat.c`: error numbers, `kzalloc`/`kfree` with a live counter, `copy_*_user`, fault injection.
- `include/klist.h`: `list_head`, `list_add`, `list_add_tail`, `list_del`, `list_for_each(_safe)`, `container_of`.
- `include/kfs.h`, `src/kfs.c`: `inode`, `file`, `file_operations`, chrdev registry, device-node table, fake VFS.
- `include/mydev.h`, `src/mydev.c`: the `mydev` driver (64-byte buffer, per-open session, ioctls).
- `src/main.c`: the "user app" and the test script (init unwind, normal I/O, error paths, unload, micro-benchmark).

## Build, run, debug
Run from the repository root `D:\EmbeddedCCPlusPractise` (where `CMakePresets.json` lives), not from this lab folder.
```powershell
cd D:\EmbeddedCCPlusPractise
cmake --preset debug
cmake --build --preset debug --target lab06_sim_char_driver
.\build\debug\labs\lab06-sim-char-driver\lab06_sim_char_driver.exe
```
In VS Code: select the `lab06_sim_char_driver` launch target in CMake Tools, then run **Debug CMake lab target (gdb)** (F5).
Break in `mydev_write` and watch `*f`, `*(struct mydev_session*)f->private_data`, `g_dev`.

## Things to notice
- `mydev_write` copies into a bounce buffer first, so a faulting `copy_from_user` cannot leave the device buffer half-written, and it does a short write instead of overflowing.
- `read`/`write`/`ioctl` never allocate; only `open`/`close` and init do (predictable latency, no failure mode on the hot path).
- `list_del` poisons the pointers, so use-after-delete crashes immediately.
- `ioctl` takes `karg_t` (`uintptr_t`): on Windows x64 `unsigned long` is 32 bits and truncates a pointer (LLP64). The Linux kernel (LP64) does not have this problem, but portable code must not assume it.
- The simulation has no locking. A real driver protects `g_dev` with a mutex (see lab07 for locking).

## Exercises (TODO)
1. Add `llseek` to `file_operations` and a `SEEK_SET`-style `vfs_lseek` with range checks.
2. Add `MYDEV_IOC_GETSTATS` that copies a whole struct to user space with one `copy_to_user`.
3. Add a `poll`-like `readable` flag and return `-EAGAIN` for non-blocking reads on an empty device.
4. Make `unregister_chrdev` refuse (or defer) while files are open, as a module refcount would.
5. Add a mutex around the buffer (pthread) and reason about which `copy_*_user` calls may sleep.

## Interview questions
- What is the difference between `file` and `inode`? What is `private_data` for?
- What do `copy_to_user` / `copy_from_user` return, and why not use `memcpy` on a user pointer?
- Explain `container_of`. Why is `offsetof` needed, and why is the list node embedded instead of pointing to the object?
- Why does the goto-unwind idiom free in reverse order of acquisition? What bugs appear if you forget one label?
- Which errno do you return for: bad ioctl command, bad user pointer, device busy, no memory, no such device?
- What is a major/minor number? Static vs dynamic allocation?
- Why must `read` return 0 at EOF and a short count rather than an error when less data is available?
- Why should the hot path avoid allocation, and what is `GFP_ATOMIC` vs `GFP_KERNEL`?
