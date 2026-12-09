#include "kcompat.h"

#include <stdlib.h>
#include <string.h>

static unsigned g_live;
static unsigned g_alloc_countdown;
static bool g_uaccess_fault;

const char *kstrerror(long long err)
{
    switch (err < 0 ? -err : err) {
    case 0: return "OK";
    case K_EBADF: return "-EBADF";
    case K_ENOMEM: return "-ENOMEM";
    case K_EFAULT: return "-EFAULT";
    case K_EBUSY: return "-EBUSY";
    case K_ENODEV: return "-ENODEV";
    case K_EINVAL: return "-EINVAL";
    case K_EMFILE: return "-EMFILE";
    case K_ENOTTY: return "-ENOTTY";
    case K_ENOSPC: return "-ENOSPC";
    default: return "-E???";
    }
}

void kfault_fail_alloc_nth(unsigned n)
{
    g_alloc_countdown = n;
}

void kfault_uaccess(bool on)
{
    g_uaccess_fault = on;
}

void *kzalloc(size_t n)
{
    if (g_alloc_countdown != 0 && --g_alloc_countdown == 0) {
        return NULL;
    }
    void *p = calloc(1, n);
    if (p != NULL) {
        g_live++;
    }
    return p;
}

void kfree(void *p)
{
    if (p != NULL) {
        g_live--;
        free(p);
    }
}

unsigned kmem_live(void)
{
    return g_live;
}

/* A real kernel faults on bad user addresses; we model that as NULL or the injected flag. */
size_t copy_to_user(void __user *to, const void *from, size_t n)
{
    if (to == NULL || g_uaccess_fault) {
        return n;
    }
    memcpy(to, from, n);
    return 0;
}

size_t copy_from_user(void *to, const void __user *from, size_t n)
{
    if (from == NULL || g_uaccess_fault) {
        return n;
    }
    memcpy(to, from, n);
    return 0;
}
