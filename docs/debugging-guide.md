# Debugging the labs in VS Code Insiders

How to build and debug any lab with a breakpoint. Everything is driven by CMake, because each lab has several source files and its own include folder.

Repository root: `D:\EmbeddedCCPlusPractise` (contains `CMakeLists.txt` and `CMakePresets.json`).

## Why the labs are one CMake project
The root `CMakeLists.txt` adds all ten labs with `add_subdirectory(...)`, so CMake sees one project with ten executable targets (`lab01_bits_registers` ... `lab10_performance_cache`). That is why CMake Tools asks you to choose a target.

## Do NOT use the "Debug C/C++ File" button for labs
The play button at the top right of the editor (**Debug C/C++ File** / **Run C/C++ File**) compiles only the open file, for example `gcc main.c`. It ignores CMake, so it fails to link labs that have several `.c` files (lab01 needs `bitops.c`) and does not know the lab's `include/` folder.

![Debug C/C++ File button - not for the labs](images/debug-cpp-file-button.png)

## Steps (once per VS Code window)
1. Open `EmbeddedCCPlusPractise.code-workspace` in a normal window (not the chat or agents view).
2. `Ctrl+Shift+P` -> **CMake: Select Configure Preset** -> **debug**.
3. `Ctrl+Shift+P` -> **CMake: Set Build and Launch/Debug Target** -> pick the lab, for example `lab01_bits_registers`.

There are three similar commands:

| Command | What it sets |
|---|---|
| **CMake: Set Build and Launch/Debug Target** | Both of the settings below in one step (recommended) |
| **CMake: Set Build Target** | What the status bar **Build** button compiles (`all` = every lab) |
| **CMake: Set Launch/Debug Target** | Which `.exe` runs when you debug |

![The three CMake set-target commands](images/cmake-set-target-commands.png)

To switch labs later, run the same command again and pick another lab. The selected target, not the file you have open, decides what runs.

## Debug with a breakpoint
1. Open a source file of the selected lab and click the left margin to set a breakpoint.
2. Press `F5` and choose **Debug CMake lab target (gdb)**.
   It first runs the `cmake build (debug preset)` task (configure + build), then starts GDB on the selected target.
3. Alternatively run `Ctrl+Shift+P` -> **CMake: Debug**, or click the bug icon in the CMake Tools status bar.

![Choose "Debug CMake lab target (gdb)"](images/debug-config-picker.png)

Do not pick the other entries for the labs:
- **Debug C (gdb)** / **Debug C++ (gdb)** / **C/C++: gcc.exe build and debug active file** compile only the open file. They are meant for single-file practice such as `hello.c` and `hello.cpp`.
- **(gdb) Launch** and **(Windows) Launch** are blank templates that need a program path.

After the first choice, F5 reuses the same configuration.

## Stepping keys
| Key | Action |
|---|---|
| `F5` | continue |
| `F10` | step over |
| `F11` | step into |
| `Shift+F11` | step out |
| `Shift+F5` | stop |

## Inspecting values and addresses
Add these in the **Watch** panel or type `-exec <gdb command>` in the Debug Console. Examples use a `uint8_t reg` variable.

| Goal | Expression |
|---|---|
| Value as a number | `(int)reg` |
| Hex value | `reg,x` |
| Address, without garbage text | `(void*)&reg` |
| Byte at a specific address | `*(unsigned char*)0x5ffe6e` |
| Byte just before `reg` | `*((unsigned char*)&reg - 1)` |
| 16 bytes in hex from an address | `-exec x/16xb 0x5ffe6e` |
| Unsigned decimal | `(unsigned)reg` or `-exec p/u reg` |

Why some output looks odd:
- **`reg = 142 '�'`**: `uint8_t` is `unsigned char`, so the debugger also prints the character. 142 is above 127, so it is not printable. The number is the real value.
- **`&reg = 0x... "�\020�_"`**: `&reg` is an `unsigned char *`, so the debugger reads it as a C string and prints the bytes after the address until a zero byte. The address itself is correct. Use `(void*)&reg`.
- **`reg,d = -114`**: `,d` prints a signed decimal, and `0x8E` as a signed 8-bit value is -114. The variable is really unsigned and holds 142.
- **`reg,u` gives `-var-create: unable to create variable object`**: the Watch panel does not accept the `,u` suffix. Use `(unsigned)reg`.
- **Addresses change between runs.** A local variable lives on the stack, so its address is not a hardware register address.

## Troubleshooting
- **`gcc` or `cmake` not found**: open a new VS Code window or terminal so the updated PATH is picked up.
- **Wrong program runs**: check the launch target with **CMake: Set Build and Launch/Debug Target**.
- **Build folder in a strange state**: it is disposable. Delete `build\` and run `cmake --preset debug` again.
- **Breakpoint not hit**: confirm the lab is built with the `debug` preset (`-g -O0`), not `release`.
