#ifndef GY68_MY_IOCTL_H
#define GY68_MY_IOCTL_H
#include <linux/ioctl.h>
#include <linux/types.h>

/* Kernel/user shared data. Temperature: 0.1 C, pressure: Pa. */
struct gy68_data {
    __s32 temperature;
    __s32 pressure;
};
#define MY_IOCTL_MAGIC 'k'
#define MY_IOCTL_CMD_GET_DATA _IOR(MY_IOCTL_MAGIC, 6, struct gy68_data)
#endif
