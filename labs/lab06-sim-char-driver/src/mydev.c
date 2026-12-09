#include "mydev.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Per-open state, found again through file->private_data. */
struct mydev_session {
    struct list_head node;
    unsigned long reads, writes;
    bool upper;
};

struct mydev_class { /* stands in for a sysfs class entry */
    char name[16];
};

static struct {
    char *buf;
    size_t len;
    unsigned open_count;
    struct list_head sessions;
    struct mydev_class *cls;
    bool registered;
} g_dev;

static int mydev_open(struct inode *ino, struct file *f)
{
    (void)ino;
    if (g_dev.open_count >= MYDEV_MAX_OPENERS) {
        return -K_EBUSY;
    }
    struct mydev_session *s = kzalloc(sizeof *s);
    if (s == NULL) {
        return -K_ENOMEM;
    }
    list_add_tail(&s->node, &g_dev.sessions);
    g_dev.open_count++;
    f->private_data = s;
    return 0;
}

static int mydev_release(struct inode *ino, struct file *f)
{
    (void)ino;
    struct mydev_session *s = f->private_data;
    if (s == NULL) {
        return -K_EINVAL;
    }
    list_del(&s->node);
    kfree(s);
    f->private_data = NULL;
    g_dev.open_count--;
    return 0;
}

static kssize_t mydev_read(struct file *f, char __user *ubuf, size_t count, koff_t *ppos)
{
    struct mydev_session *s = f->private_data;
    if (*ppos < 0 || (size_t)*ppos >= g_dev.len) {
        return 0; /* EOF */
    }
    size_t pos = (size_t)*ppos;
    size_t n = (count < g_dev.len - pos) ? count : g_dev.len - pos;
    if (copy_to_user(ubuf, g_dev.buf + pos, n) != 0) {
        return -K_EFAULT;
    }
    *ppos += (koff_t)n;
    s->reads++;
    return (kssize_t)n;
}

static kssize_t mydev_write(struct file *f, const char __user *ubuf, size_t count, koff_t *ppos)
{
    struct mydev_session *s = f->private_data;
    char bounce[MYDEV_BUF_SIZE];
    if (*ppos < 0 || (size_t)*ppos >= MYDEV_BUF_SIZE) {
        return -K_ENOSPC;
    }
    size_t pos = (size_t)*ppos;
    size_t n = (count < MYDEV_BUF_SIZE - pos) ? count : MYDEV_BUF_SIZE - pos; /* short write, never overflow */
    /* Copy into a bounce buffer first so a fault cannot leave the device buffer half-written. */
    if (copy_from_user(bounce, ubuf, n) != 0) {
        return -K_EFAULT;
    }
    for (size_t i = 0; i < n; i++) {
        g_dev.buf[pos + i] = s->upper ? (char)toupper((unsigned char)bounce[i]) : bounce[i];
    }
    if (pos + n > g_dev.len) {
        g_dev.len = pos + n;
    }
    *ppos += (koff_t)n;
    s->writes++;
    return (kssize_t)n;
}

static long mydev_ioctl(struct file *f, unsigned cmd, karg_t arg)
{
    struct mydev_session *s = f->private_data;
    switch (cmd) {
    case MYDEV_IOC_RESET:
        memset(g_dev.buf, 0, MYDEV_BUF_SIZE);
        g_dev.len = 0;
        return 0;
    case MYDEV_IOC_GETLEN: {
        unsigned v = (unsigned)g_dev.len;
        if (copy_to_user((unsigned __user *)arg, &v, sizeof v) != 0) {
            return -K_EFAULT;
        }
        return 0;
    }
    case MYDEV_IOC_SETUPPER:
        s->upper = (arg != 0);
        return 0;
    default:
        return -K_ENOTTY;
    }
}

const struct file_operations mydev_fops = {
    .open = mydev_open,
    .release = mydev_release,
    .read = mydev_read,
    .write = mydev_write,
    .unlocked_ioctl = mydev_ioctl,
};

/* Classic goto unwind: each label undoes exactly the steps that already succeeded, in reverse order. */
int mydev_init(void)
{
    int ret;

    memset(&g_dev, 0, sizeof g_dev);
    INIT_LIST_HEAD(&g_dev.sessions);

    g_dev.buf = kzalloc(MYDEV_BUF_SIZE);
    if (g_dev.buf == NULL) {
        ret = -K_ENOMEM;
        goto out;
    }
    ret = register_chrdev(MYDEV_MAJOR, "mydev", &mydev_fops);
    if (ret < 0) {
        goto err_free_buf;
    }
    ret = vfs_mknod(MYDEV_PATH, MYDEV_MAJOR, 0);
    if (ret < 0) {
        goto err_unregister;
    }
    g_dev.cls = kzalloc(sizeof *g_dev.cls);
    if (g_dev.cls == NULL) {
        ret = -K_ENOMEM;
        goto err_unlink;
    }
    strcpy(g_dev.cls->name, "mydev");
    g_dev.registered = true;
    return 0;

err_unlink:
    vfs_unlink(MYDEV_PATH);
err_unregister:
    unregister_chrdev(MYDEV_MAJOR);
err_free_buf:
    kfree(g_dev.buf);
    g_dev.buf = NULL;
out:
    return ret;
}

int mydev_exit(void)
{
    if (!g_dev.registered) {
        return -K_ENODEV;
    }
    if (g_dev.open_count != 0) {
        return -K_EBUSY;
    }
    kfree(g_dev.cls);
    vfs_unlink(MYDEV_PATH);
    unregister_chrdev(MYDEV_MAJOR);
    kfree(g_dev.buf);
    memset(&g_dev, 0, sizeof g_dev);
    return 0;
}

void mydev_dump_sessions(void)
{
    struct list_head *pos;
    unsigned i = 0;
    list_for_each(pos, &g_dev.sessions) {
        const struct mydev_session *s = list_entry(pos, struct mydev_session, node);
        printf("    session %u: reads=%lu writes=%lu upper=%d\n", i++, s->reads, s->writes, (int)s->upper);
    }
}
