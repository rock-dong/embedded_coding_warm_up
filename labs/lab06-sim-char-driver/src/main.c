#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "mydev.h"

static int g_failures;

/* Print the result and compare against the expected value. */
static void expect(const char *what, long long rc, long long want)
{
    bool ok = (rc == want);
    if (rc < 0) {
        printf("  %-34s -> %-9s %s\n", what, kstrerror(rc), ok ? "ok" : "MISMATCH");
    } else {
        printf("  %-34s -> %-9lld %s\n", what, rc, ok ? "ok" : "MISMATCH");
    }
    if (!ok) {
        g_failures++;
    }
}

static void expect_clean(const char *what, unsigned base_live)
{
    bool ok = kmem_live() == base_live && vfs_node_count() == 0 && chrdev_count() == 0;
    printf("  %-34s -> live=%u nodes=%u chrdevs=%u %s\n", what, kmem_live(), vfs_node_count(), chrdev_count(),
           ok ? "clean" : "LEAK");
    if (!ok) {
        g_failures++;
    }
}

static void test_init_unwind(void)
{
    printf("[1] driver init: fail each step, verify the unwind leaves nothing behind\n");
    static const char *const steps[] = { "alloc device buffer", "register_chrdev", "mknod /dev/mydev",
                                         "alloc sysfs class" };
    for (unsigned n = 1; n <= 4; n++) {
        char what[64];
        (void)snprintf(what, sizeof what, "init, kzalloc #%u fails (%s)", n, steps[n - 1]);
        kfault_fail_alloc_nth(n);
        expect(what, mydev_init(), -K_ENOMEM);
        kfault_fail_alloc_nth(0);
        expect_clean("  state after failed init", 0);
    }
    int squat = register_chrdev(MYDEV_MAJOR, "squatter", &mydev_fops);
    expect("squatter takes major 240", squat, (long long)MYDEV_MAJOR);
    expect("init with major busy", mydev_init(), -K_EBUSY);
    expect("unregister squatter", unregister_chrdev(MYDEV_MAJOR), 0);
    expect_clean("  state after failed init", 0);
    expect("init, no faults", mydev_init(), 0);
}

static void test_user_app(void)
{
    printf("\n[2] user app: open/write/read/ioctl/close through the fake VFS\n");
    char out[MYDEV_BUF_SIZE + 1] = { 0 };
    unsigned len = 0;
    const char msg[] = "hello kernel";

    int fd = vfs_open(MYDEV_PATH, 0);
    expect("open #1", fd, 0);
    int fd2 = vfs_open(MYDEV_PATH, 0);
    expect("open #2", fd2, 1);
    expect("open #3 (exceeds MAX_OPENERS)", vfs_open(MYDEV_PATH, 0), -K_EBUSY);

    expect("write \"hello kernel\"", vfs_write(fd, msg, sizeof msg - 1), (long long)(sizeof msg - 1));
    expect("ioctl GETLEN", vfs_ioctl(fd, MYDEV_IOC_GETLEN, (karg_t)&len), 0);
    expect("  length reported", (long long)len, (long long)(sizeof msg - 1));
    expect("read via second fd", vfs_read(fd2, out, MYDEV_BUF_SIZE), (long long)(sizeof msg - 1));
    printf("    data: \"%s\"\n", out);
    expect("read again at EOF", vfs_read(fd2, out, MYDEV_BUF_SIZE), 0);

    expect("ioctl SETUPPER(1)", vfs_ioctl(fd, MYDEV_IOC_SETUPPER, 1), 0);
    expect("write \"!abc\" (appended, upper)", vfs_write(fd, "!abc", 4), 4);
    memset(out, 0, sizeof out);
    expect("read rest via second fd", vfs_read(fd2, out, MYDEV_BUF_SIZE), 4);
    printf("    data: \"%s\"\n", out);
    mydev_dump_sessions();

    printf("\n[3] error paths\n");
    expect("write(NULL user ptr)", vfs_write(fd, NULL, 4), -K_EFAULT);
    kfault_uaccess(true);
    expect("write, uaccess fault injected", vfs_write(fd, msg, 4), -K_EFAULT);
    expect("read, uaccess fault injected", vfs_read(fd2, out, 1), 0); /* EOF: nothing to copy */
    expect("ioctl GETLEN, uaccess fault", vfs_ioctl(fd, MYDEV_IOC_GETLEN, (karg_t)&len), -K_EFAULT);
    kfault_uaccess(false);
    expect("ioctl unknown command", vfs_ioctl(fd, MYDEV_IOC(99u), 0), -K_ENOTTY);
    expect("read on bad fd", vfs_read(3, out, 1), -K_EBADF);
    expect("open missing node", vfs_open("/dev/nothing", 0), -K_ENODEV);
    char big[MYDEV_BUF_SIZE * 2];
    memset(big, 'x', sizeof big);
    expect("oversized write (short write)", vfs_write(fd, big, sizeof big), (long long)(MYDEV_BUF_SIZE - 16u));
    expect("write when buffer full", vfs_write(fd, big, 1), -K_ENOSPC);
    expect("close #1", vfs_close(fd), 0);
    expect("close #2", vfs_close(fd2), 0);
    expect("close twice", vfs_close(fd2), -K_EBADF);

    unsigned live = kmem_live();
    kfault_fail_alloc_nth(2); /* VFS struct file succeeds, driver session alloc fails */
    expect("open, driver kzalloc fails", vfs_open(MYDEV_PATH, 0), -K_ENOMEM);
    kfault_fail_alloc_nth(0);
    expect("  no leak after failed open", (long long)(kmem_live() - live), 0);
}

static void test_unload(void)
{
    printf("\n[4] unload while open, then clean unload\n");
    int fd = vfs_open(MYDEV_PATH, 0);
    expect("open", fd, 0);
    expect("rmmod while open", mydev_exit(), -K_EBUSY);
    expect("close", vfs_close(fd), 0);
    expect("rmmod", mydev_exit(), 0);
    expect("open after unload", vfs_open(MYDEV_PATH, 0), -K_ENODEV);
    expect_clean("  final state", 0);
}

static void bench(void)
{
    printf("\n[5] cost of the dispatch path (no allocation in read/write/ioctl)\n");
    enum { N = 200000 };
    expect("init", mydev_init(), 0);
    int fd = vfs_open(MYDEV_PATH, 0);
    unsigned len = 0;
    struct timespec t0, t1;

    (void)timespec_get(&t0, TIME_UTC);
    for (int i = 0; i < N; i++) {
        (void)vfs_ioctl(fd, MYDEV_IOC_GETLEN, (karg_t)&len);
    }
    (void)timespec_get(&t1, TIME_UTC);
    double ioctl_ns = ((double)(t1.tv_sec - t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - t0.tv_nsec)) / N;

    (void)timespec_get(&t0, TIME_UTC);
    for (int i = 0; i < N; i++) {
        (void)vfs_close(vfs_open(MYDEV_PATH, 0)); /* kzalloc + list_add + list_del + kfree twice */
    }
    (void)timespec_get(&t1, TIME_UTC);
    double open_ns = ((double)(t1.tv_sec - t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - t0.tv_nsec)) / N;

    printf("  ioctl dispatch ~%.0f ns, open+close ~%.0f ns (debug build, coarse clock)\n", ioctl_ns, open_ns);
    expect("close", vfs_close(fd), 0);
    expect("rmmod", mydev_exit(), 0);
    expect_clean("  leak check", 0);
}

int main(void)
{
    printf("Lab 06: simulated Linux character driver (user space)\n\n");
    test_init_unwind();
    test_user_app();
    test_unload();
    bench();
    printf("\n%s (%d failed checks)\n", g_failures == 0 ? "ALL OK" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
