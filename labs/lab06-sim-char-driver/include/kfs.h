#ifndef KFS_H
#define KFS_H

#include <stddef.h>

#include "kcompat.h"
#include "klist.h"

struct inode {
    struct list_head node; /* link in the device-node table */
    char name[24];
    unsigned major, minor;
};

struct file;

struct file_operations {
    int (*open)(struct inode *, struct file *);
    int (*release)(struct inode *, struct file *);
    kssize_t (*read)(struct file *, char __user *, size_t, koff_t *);
    kssize_t (*write)(struct file *, const char __user *, size_t, koff_t *);
    long (*unlocked_ioctl)(struct file *, unsigned, karg_t);
};

struct file {
    const struct file_operations *f_op;
    struct inode *f_inode;
    koff_t f_pos;
    unsigned f_flags;
    void *private_data; /* driver-owned per-open state */
};

/* Character device registry. major == 0 asks for a dynamic major. Returns major or -errno. */
int register_chrdev(unsigned major, const char *name, const struct file_operations *fops);
int unregister_chrdev(unsigned major);
unsigned chrdev_count(void);

/* Device nodes (what mknod would create under /dev). */
int vfs_mknod(const char *path, unsigned major, unsigned minor);
int vfs_unlink(const char *path);
unsigned vfs_node_count(void);

/* Fake VFS: system-call entry points that dispatch through struct file_operations. */
int vfs_open(const char *path, unsigned flags);
kssize_t vfs_read(int fd, void __user *buf, size_t count);
kssize_t vfs_write(int fd, const void __user *buf, size_t count);
long vfs_ioctl(int fd, unsigned cmd, karg_t arg);
int vfs_close(int fd);

#endif
