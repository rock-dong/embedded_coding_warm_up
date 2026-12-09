#ifndef KCOMPAT_H
#define KCOMPAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Marks pointers that come from "user space". Documentation only in this simulation. */
#define __user

/* Own error numbers (not <errno.h>) so nothing clashes with the host C library. */
enum {
    K_EBADF = 9,
    K_ENOMEM = 12,
    K_EFAULT = 14,
    K_EBUSY = 16,
    K_ENODEV = 19,
    K_EINVAL = 22,
    K_EMFILE = 24,
    K_ENOTTY = 25,
    K_ENOSPC = 28
};

typedef ptrdiff_t kssize_t;
typedef long long koff_t;
typedef uintptr_t karg_t; /* ioctl argument: must hold a pointer (unsigned long is 32-bit on Windows x64) */

const char *kstrerror(long long err); /* takes the negative return value */

/* kzalloc/kfree with a live-allocation counter and failure injection. */
void *kzalloc(size_t n);
void kfree(void *p);
unsigned kmem_live(void);
void kfault_fail_alloc_nth(unsigned n); /* make the n-th kzalloc from now fail, 0 = off */
void kfault_uaccess(bool on);           /* make every copy_*_user fault */

/* Like the kernel: return the number of bytes that could NOT be copied. */
size_t copy_to_user(void __user *to, const void *from, size_t n);
size_t copy_from_user(void *to, const void __user *from, size_t n);

#endif
