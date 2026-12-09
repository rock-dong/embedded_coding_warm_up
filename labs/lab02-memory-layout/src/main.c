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

static void pointer_demo(const int *decayed)
{
    /* Here the array has decayed: sizeof gives the pointer size, the length is lost. */
    printf("  inside callee: sizeof(decayed)=%zu (pointer, not array)\n", sizeof decayed);
}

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

/* Safe alternative to `return &local`: the caller owns the storage. */
static int format_temp(char *out, size_t out_len, int milli_c)
{
    if (out == NULL || out_len == 0u) {
        return -1;
    }
    int n = snprintf(out, out_len, "%d.%03d C", milli_c / 1000, abs(milli_c % 1000));
    return (n < 0 || (size_t)n >= out_len) ? -1 : n;
}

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
