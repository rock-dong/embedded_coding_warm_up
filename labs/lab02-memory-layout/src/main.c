/*
 * Lab 02 - Memory layout.
 *
 * Purpose: learn how data really sits in memory on a microcontroller: struct padding and
 * alignment, which object lives in .data/.bss/.rodata/stack/heap (and what it costs in flash vs
 * RAM), pointer arithmetic, dangling pointers and misaligned access. These decide RAM budget,
 * stability (faults, undefined behaviour) and are staple interview topics.
 *
 * Demos in this file (one print_* function each, numbered 1-6 in the output):
 *   1 layout       - sizeof/alignof/offsetof of a padded vs reordered struct.
 *   2 regions      - addresses of objects from each memory region.
 *   3 pointers     - pointer arithmetic, array-to-pointer decay, one-past-the-end.
 *   4 scope        - dangling pointer after a block scope ends (never dereferenced).
 *   5 raw bytes    - hex dump of a guarded buffer and of a uint32_t (endianness).
 *   6 misalignment - safe unaligned loads instead of casting a byte pointer.
 *
 * Run / debug (target lab02_memory_layout), from the repo root D:\EmbeddedCCPlusPractise:
 *   cmake --build --preset debug --target lab02_memory_layout
 *   .\build\debug\labs\lab02-memory-layout\lab02_memory_layout.exe
 *
 * Expected output (exit code 0): sensor_bad_t size=32 vs sensor_good_t size=24 (8 bytes saved per
 * element on a 64-bit host); addresses vary per run (ASLR). Debugger: watch arena, &word and
 * sizeof(sensor_bad_t); open the Memory view at &arena[6] to see the 0x5A among 0xAA bytes.
 */
#include <inttypes.h>
#include <stdalign.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "memdump.h"

/* Members in "natural" order: the compiler inserts padding to satisfy alignment. */
typedef struct {
    uint8_t  a;
    uint64_t f;
    uint8_t  c;
    uint32_t b;
    uint8_t  e;
    uint16_t d;
} sensor_bad_t;

/* Same members, largest alignment first: padding only at the tail. */
typedef struct {
    uint64_t f;
    uint32_t b;
    uint16_t d;
    uint8_t  a;
    uint8_t  c;
    uint8_t  e;
} sensor_good_t;

_Static_assert(sizeof(sensor_good_t) <= sizeof(sensor_bad_t), "reordering must not grow the struct");
_Static_assert(sizeof(sensor_good_t) % alignof(sensor_good_t) == 0, "size is a multiple of alignment");

/* Wire format is defined by explicit offsets, not by struct layout (no packing needed). */
enum { WIRE_ID = 0, WIRE_TEMP = 1, WIRE_TS = 3, WIRE_LEN = 7 };

static int      g_initialised = 42;            /* .data  */
static int      g_zeroed;                      /* .bss   */
static const int g_table[4] = {1, 2, 3, 4};    /* .rodata */
static char     g_big_bss[4096];               /* costs RAM but no flash image */

#define PRINT_ADDR(label, ptr) printf("  %-22s %p\n", (label), (const void *)(ptr))

/*
 * Demo 1: prints size, alignment and member offsets of sensor_bad_t (32 bytes, padding after a, c
 * and e) and sensor_good_t (24 bytes), then the RAM saved for 1000 elements (8000 bytes).
 * Interview point: sizeof exceeds the sum of members because of padding; padding is uninitialised.
 */
static void print_layout(void)
{
    printf("== 1. sizeof / alignof / offsetof ==\n");
    printf("  sensor_bad_t : size=%zu align=%zu\n", sizeof(sensor_bad_t), alignof(sensor_bad_t));
    printf("    a@%zu f@%zu c@%zu b@%zu e@%zu d@%zu\n", offsetof(sensor_bad_t, a),
           offsetof(sensor_bad_t, f), offsetof(sensor_bad_t, c), offsetof(sensor_bad_t, b),
           offsetof(sensor_bad_t, e), offsetof(sensor_bad_t, d));
    printf("  sensor_good_t: size=%zu align=%zu\n", sizeof(sensor_good_t), alignof(sensor_good_t));
    printf("    f@%zu b@%zu d@%zu a@%zu c@%zu e@%zu\n", offsetof(sensor_good_t, f),
           offsetof(sensor_good_t, b), offsetof(sensor_good_t, d), offsetof(sensor_good_t, a),
           offsetof(sensor_good_t, c), offsetof(sensor_good_t, e));
    printf("  saved per element: %zu bytes; x1000 elements = %zu bytes of RAM\n",
           sizeof(sensor_bad_t) - sizeof(sensor_good_t),
           1000u * (sizeof(sensor_bad_t) - sizeof(sensor_good_t)));
    printf("  Padding bytes are uninitialised: memset the struct before memcmp/CRC/send.\n");
}

/*
 * Demo 2: prints the address of a function, string literal, const table, .data and .bss globals,
 * a function-static, a stack local and a malloc'd block to show the region each lives in.
 * Interview point: .data costs flash AND RAM, .bss only RAM, .rodata only flash.
 */
static void print_regions(void)
{
    static int s_local_static = 7;           /* .data, function scope */
    int stack_var = 1;
    int *heap_var = malloc(sizeof *heap_var);
    const char *literal = "hello";           /* pointer on stack, text in .rodata */

    printf("\n== 2. Where things live ==\n");
    PRINT_ADDR("code (main-ish fn)", (uintptr_t)&print_regions);
    PRINT_ADDR("literal (.rodata)", literal);
    PRINT_ADDR("g_table (.rodata)", g_table);
    PRINT_ADDR("g_initialised (.data)", &g_initialised);
    PRINT_ADDR("s_local_static(.data)", &s_local_static);
    PRINT_ADDR("g_zeroed (.bss)", &g_zeroed);
    PRINT_ADDR("g_big_bss (.bss)", g_big_bss);
    PRINT_ADDR("stack_var (stack)", &stack_var);
    PRINT_ADDR("heap_var (heap)", heap_var);
    printf("  Embedded: .data costs flash AND RAM (copied at boot), .bss costs RAM only (zeroed),\n"
           "  .rodata stays in flash, stack/heap size are linker-script decisions.\n");
    free(heap_var);
}

/* Helper for demo 3: takes the array as a parameter, so it is really just an 'int *'. */
static void pointer_demo(const int *decayed)
{
    /* Here the array has decayed: sizeof gives the pointer size, the length is lost. */
    printf("  inside callee: sizeof(decayed)=%zu (pointer, not array)\n", sizeof decayed);
}

/*
 * Demo 3: sizeof(arr)=16 here but sizeof of the decayed pointer in pointer_demo is 8 (4 on a
 * 32-bit MCU); p+1 advances by sizeof(int); p[2] == *(p+2) == 2[p]; a byte pointer sees arr[1]
 * at +4. Interview point: one-past-the-end is a valid pointer, dereferencing it is not.
 */
static void print_pointers(void)
{
    int arr[4] = {10, 20, 30, 40};
    int *p = arr;                 /* decay: &arr[0] */
    int *end = arr + 4;           /* one-past-the-end is legal, dereferencing it is not */
    uint8_t *bytes = (uint8_t *)arr;

    printf("\n== 3. Pointer arithmetic and array decay ==\n");
    printf("  sizeof(arr)=%zu, elements=%zu\n", sizeof arr, sizeof arr / sizeof arr[0]);
    pointer_demo(arr);
    printf("  p+1 moves %td bytes (scaled by sizeof(int)); end-p=%td elements\n",
           (const char *)(p + 1) - (const char *)p, end - p);
    printf("  *(p+2)=%d, p[2]=%d, 2[p]=%d (all the same)\n", *(p + 2), p[2], 2[p]);
    printf("  byte-pointer view: bytes+4 is arr[1]? %s\n", (bytes + 4 == (uint8_t *)&arr[1]) ? "yes" : "no");
    printf("  Never subtract/compare pointers from different objects: undefined behaviour.\n");
}

/*
 * Demo 4: keeps a pointer to an inner-block local after the block ends. Only the stale address
 * is printed, never the pointee (that would be undefined behaviour); the pointer is then NULLed.
 * Interview point: returning/keeping the address of a local is a dangling-pointer bug.
 */
static void print_scope_lifetime(void)
{
    int *saved = NULL;
    uintptr_t addr_inside = 0;
    {
        int inner = 99;
        saved = &inner;
        addr_inside = (uintptr_t)saved;
        printf("\n== 4. Dangling pointer / use-after-scope ==\n");
        printf("  inner=%d at %p (valid here)\n", *saved, (const void *)saved);
    }
    /* `saved` now dangles: dereferencing it is UB (stale value, overwritten slot, or crash).
     * We only print the address, never the pointee. Fix it by dropping the pointer. */
    printf("  after scope: pointer value still 0x%" PRIxPTR " but object is dead -> set to NULL\n", addr_inside);
    saved = NULL;
    printf("  saved is %s\n", saved == NULL ? "NULL (a crash you can debug beats silent corruption)" : "?");
    printf("  Safe patterns: caller-provided buffer, static storage, or pool/heap with clear owner.\n");
}

/*
 * Safe alternative to `return &local`: the caller owns the storage. Formats milli-degrees as
 * "-12.345 C" into out; returns the length, or -1 on bad arguments or truncation (never overflows).
 */
static int format_temp(char *out, size_t out_len, int milli_c)
{
    if (out == NULL || out_len == 0u) {
        return -1;
    }
    int n = snprintf(out, out_len, "%d.%03d C", milli_c / 1000, abs(milli_c % 1000));
    return (n < 0 || (size_t)n >= out_len) ? -1 : n;
}

/*
 * Demo 5: dumps a 16-byte local filled with 0xAA and one 0x5A marker (arena[6]) with neighbours,
 * dumps a uint32_t 0x11223344 (bytes 44 33 22 11 on little-endian), and exercises format_temp
 * with a big enough buffer (9 chars) and a too-small one (-1). Mirrors the debugger Memory view.
 */
static void print_bytes_demo(void)
{
    /* Like staring at a uint8_t in the debugger memory view: a guard-surrounded local. */
    uint8_t arena[16];
    memset(arena, 0xAA, sizeof arena);
    arena[6] = 0x5A;
    uint32_t word = 0x11223344u;

    printf("\n== 5. Raw bytes ==\n");
    printf("  arena[6]=0x5A marked with '<' among 0xAA neighbours:\n");
    mem_dump_around(arena, sizeof arena, 6, 1);
    printf("  uint32_t 0x11223344 stored as:\n");
    mem_dump(&word, sizeof word, SIZE_MAX);
    printf("  host is %s-endian\n", arena[0] == 0xAAu && *(const uint8_t *)&word == 0x44u ? "little" : "big");

    char buf[16];
    char tiny[4];
    printf("  format_temp -> %d, \"%s\"\n", format_temp(buf, sizeof buf, -12345), buf);
    printf("  format_temp(tiny) -> %d (truncation reported, never overflows)\n",
           format_temp(tiny, sizeof tiny, 25000));
}

/*
 * Demo 6: reads a 32-bit little-endian timestamp that starts at wire[3] (not 4-byte aligned) with
 * a memcpy-based and a byte-wise loader; both give 0x12345678. Interview point: casting the byte
 * pointer to uint32_t * is undefined, and packed structs hide the cost instead of removing it.
 */
static void print_misalignment(void)
{
    uint8_t wire[WIRE_LEN + 4] = {0x01, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12, 0, 0, 0, 0};
    printf("\n== 6. Misalignment ==\n");
    printf("  wire[WIRE_TS] at %p aligned to 4? %s\n", (const void *)&wire[WIRE_TS],
           is_aligned(&wire[WIRE_TS], 4) ? "yes" : "NO");
    /* *(uint32_t *)&wire[3] would be UB: Cortex-M0 faults, Cortex-M3+ is slower, x86 hides it. */
    printf("  memcpy load : 0x%08" PRIX32 "\n", load_u32_unaligned(&wire[WIRE_TS]));
    printf("  byte-wise LE: 0x%08" PRIX32 "\n", load_u32_le(&wire[WIRE_TS]));
    printf("  Prefer explicit (de)serialisation over #pragma pack / __attribute__((packed)):\n"
           "  packed members make every access slower or fault-prone and break taking addresses.\n");
}

/*
 * Runs the six demos. The final line reads g_big_bss[0] into g_zeroed so the .bss objects are
 * actually used; both are zero-initialised, so the exit code is 0.
 */
int main(void)
{
    print_layout();
    print_regions();
    print_pointers();
    print_scope_lifetime();
    print_bytes_demo();
    print_misalignment();
    g_zeroed = (int)g_big_bss[0];
    return g_zeroed;
}
