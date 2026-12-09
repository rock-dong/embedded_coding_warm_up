#ifndef MYDEV_H
#define MYDEV_H

#include "kfs.h"

#define MYDEV_MAJOR 240u
#define MYDEV_PATH "/dev/mydev"
#define MYDEV_BUF_SIZE 64u
#define MYDEV_MAX_OPENERS 2u

/* Simplified ioctl numbers: magic in the high byte, command number in the low byte. */
#define MYDEV_MAGIC 0x6Du
#define MYDEV_IOC(nr) ((MYDEV_MAGIC << 8) | (nr))
#define MYDEV_IOC_RESET MYDEV_IOC(1u)    /* clear the buffer */
#define MYDEV_IOC_GETLEN MYDEV_IOC(2u)   /* arg: unsigned __user * receives length */
#define MYDEV_IOC_SETUPPER MYDEV_IOC(3u) /* arg: 0/1, upper-case incoming data */

int mydev_init(void);  /* 0 or -errno, leaves nothing behind on failure */
int mydev_exit(void);  /* -EBUSY while someone still has it open */
void mydev_dump_sessions(void);

extern const struct file_operations mydev_fops;

#endif
