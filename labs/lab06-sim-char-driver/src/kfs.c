#include "kfs.h"

#include <string.h>

#define MAX_FDS 4u
#define DYN_MAJOR_FIRST 234u

struct chrdev {
    struct list_head list;
    unsigned major;
    const char *name;
    const struct file_operations *fops;
};

static struct list_head g_chrdevs = { &g_chrdevs, &g_chrdevs };
static struct list_head g_nodes = { &g_nodes, &g_nodes };
static struct file *g_fdtable[MAX_FDS];

static struct chrdev *find_chrdev(unsigned major)
{
    struct list_head *pos;
    list_for_each(pos, &g_chrdevs) {
        struct chrdev *cd = list_entry(pos, struct chrdev, list);
        if (cd->major == major) {
            return cd;
        }
    }
    return NULL;
}

int register_chrdev(unsigned major, const char *name, const struct file_operations *fops)
{
    if (name == NULL || fops == NULL) {
        return -K_EINVAL;
    }
    if (major == 0) {
        major = DYN_MAJOR_FIRST;
        while (major < 256u && find_chrdev(major) != NULL) {
            major++;
        }
        if (major >= 256u) {
            return -K_EBUSY;
        }
    } else if (find_chrdev(major) != NULL) {
        return -K_EBUSY;
    }
    struct chrdev *cd = kzalloc(sizeof *cd);
    if (cd == NULL) {
        return -K_ENOMEM;
    }
    cd->major = major;
    cd->name = name;
    cd->fops = fops;
    list_add_tail(&cd->list, &g_chrdevs);
    return (int)major;
}

int unregister_chrdev(unsigned major)
{
    struct chrdev *cd = find_chrdev(major);
    if (cd == NULL) {
        return -K_ENODEV;
    }
    list_del(&cd->list);
    kfree(cd);
    return 0;
}

unsigned chrdev_count(void)
{
    unsigned n = 0;
    struct list_head *pos;
    list_for_each(pos, &g_chrdevs) {
        n++;
    }
    return n;
}

static struct inode *find_inode(const char *path)
{
    struct list_head *pos;
    list_for_each(pos, &g_nodes) {
        struct inode *ino = list_entry(pos, struct inode, node);
        if (strcmp(ino->name, path) == 0) {
            return ino;
        }
    }
    return NULL;
}

int vfs_mknod(const char *path, unsigned major, unsigned minor)
{
    if (path == NULL || strlen(path) >= sizeof(((struct inode *)0)->name)) {
        return -K_EINVAL;
    }
    if (find_inode(path) != NULL) {
        return -K_EBUSY;
    }
    struct inode *ino = kzalloc(sizeof *ino);
    if (ino == NULL) {
        return -K_ENOMEM;
    }
    strcpy(ino->name, path);
    ino->major = major;
    ino->minor = minor;
    list_add_tail(&ino->node, &g_nodes);
    return 0;
}

int vfs_unlink(const char *path)
{
    struct inode *ino = (path != NULL) ? find_inode(path) : NULL;
    if (ino == NULL) {
        return -K_ENODEV;
    }
    list_del(&ino->node);
    kfree(ino);
    return 0;
}

unsigned vfs_node_count(void)
{
    unsigned n = 0;
    struct list_head *pos;
    list_for_each(pos, &g_nodes) {
        n++;
    }
    return n;
}

static struct file *fd_to_file(int fd)
{
    return (fd >= 0 && (unsigned)fd < MAX_FDS) ? g_fdtable[fd] : NULL;
}

int vfs_open(const char *path, unsigned flags)
{
    struct inode *ino = (path != NULL) ? find_inode(path) : NULL;
    if (ino == NULL) {
        return -K_ENODEV;
    }
    struct chrdev *cd = find_chrdev(ino->major);
    if (cd == NULL) {
        return -K_ENODEV; /* stale node: driver unloaded */
    }
    int fd = -1;
    for (unsigned i = 0; i < MAX_FDS; i++) {
        if (g_fdtable[i] == NULL) {
            fd = (int)i;
            break;
        }
    }
    if (fd < 0) {
        return -K_EMFILE;
    }
    struct file *f = kzalloc(sizeof *f);
    if (f == NULL) {
        return -K_ENOMEM;
    }
    f->f_op = cd->fops;
    f->f_inode = ino;
    f->f_flags = flags;
    if (f->f_op->open != NULL) {
        int ret = f->f_op->open(ino, f);
        if (ret < 0) {
            kfree(f); /* driver open failed: VFS owns and releases the struct file */
            return ret;
        }
    }
    g_fdtable[fd] = f;
    return fd;
}

kssize_t vfs_read(int fd, void __user *buf, size_t count)
{
    struct file *f = fd_to_file(fd);
    if (f == NULL) {
        return -K_EBADF;
    }
    if (f->f_op->read == NULL) {
        return -K_EINVAL;
    }
    return f->f_op->read(f, buf, count, &f->f_pos);
}

kssize_t vfs_write(int fd, const void __user *buf, size_t count)
{
    struct file *f = fd_to_file(fd);
    if (f == NULL) {
        return -K_EBADF;
    }
    if (f->f_op->write == NULL) {
        return -K_EINVAL;
    }
    return f->f_op->write(f, buf, count, &f->f_pos);
}

long vfs_ioctl(int fd, unsigned cmd, karg_t arg)
{
    struct file *f = fd_to_file(fd);
    if (f == NULL) {
        return -K_EBADF;
    }
    if (f->f_op->unlocked_ioctl == NULL) {
        return -K_ENOTTY;
    }
    return f->f_op->unlocked_ioctl(f, cmd, arg);
}

int vfs_close(int fd)
{
    struct file *f = fd_to_file(fd);
    if (f == NULL) {
        return -K_EBADF;
    }
    int ret = 0;
    if (f->f_op->release != NULL) {
        ret = f->f_op->release(f->f_inode, f);
    }
    g_fdtable[fd] = NULL;
    kfree(f);
    return ret;
}
