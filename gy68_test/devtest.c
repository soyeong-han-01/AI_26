// SPDX-License-Identifier: GPL-2.0
/* GY-68/BMP180: no sensor device-tree node required.
 * Educational single-sensor test: owns I2C address until module removal.
 */
#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/i2c.h>
#include <linux/delay.h>
#include <linux/mutex.h>
#include <linux/math64.h>
#include "my_ioctl.h"
#include "bmp180_calc.h"

static int bus = 7;
module_param(bus, int, 0444);
MODULE_PARM_DESC(bus, "I2C adapter number (default 7)");
static unsigned int major = 120;
module_param(major, uint, 0444);
MODULE_PARM_DESC(major, "Character device major (default 120)");
static dev_t devt;
static struct cdev my_cdev;
static struct i2c_client *sensor;
static struct bmp180_cal cal;
static DEFINE_MUTEX(sensor_lock);

/* Read registers using an I2C write followed by a repeated-start read. */
static int read_regs(u8 reg, u8 *buf, u16 len)
{
    struct i2c_msg msgs[2] = {
        { .addr = 0x77, .flags = 0, .len = 1, .buf = &reg },
        { .addr = 0x77, .flags = I2C_M_RD, .len = len, .buf = buf },
    };
    int ret = i2c_transfer(sensor->adapter, msgs, 2);
    return ret == 2 ? 0 : (ret < 0 ? ret : -EIO);
}

static int write_reg(u8 reg, u8 value)
{
    u8 buf[2] = { reg, value };
    int ret = i2c_master_send(sensor, buf, sizeof(buf));
    return ret == sizeof(buf) ? 0 : (ret < 0 ? ret : -EIO);
}

static u16 word_be(const u8 *p)
{
    return ((u16)p[0] << 8) | p[1];
}

static int load_calibration(void)
{
    u8 raw[22];
    int ret, i;
    ret = read_regs(0xaa, raw, sizeof(raw));
    if (ret)
        return ret;
    /* Datasheet says calibration words must not be 0 or 0xffff. */
    for (i = 0; i < sizeof(raw); i += 2)
        if (!word_be(raw + i) || word_be(raw + i) == 0xffff)
            return -EINVAL;
    cal.ac1 = (s16)word_be(raw);
    cal.ac2 = (s16)word_be(raw + 2);
    cal.ac3 = (s16)word_be(raw + 4);
    cal.ac4 = word_be(raw + 6);
    cal.ac5 = word_be(raw + 8);
    cal.ac6 = word_be(raw + 10);
    cal.b1 = (s16)word_be(raw + 12);
    cal.b2 = (s16)word_be(raw + 14);
    cal.mb = (s16)word_be(raw + 16);
    cal.mc = (s16)word_be(raw + 18);
    cal.md = (s16)word_be(raw + 20);
    return 0;
}

static int measure(struct gy68_data *data)
{
    u8 raw[3];
    s32 ut, up;
    int ret;
    /* Temperature measurement: wait at least 4.5 ms. */
    ret = write_reg(0xf4, 0x2e);
    if (ret)
        return ret;
    usleep_range(5000, 6000);
    ret = read_regs(0xf6, raw, 2);
    if (ret)
        return ret;
    ut = word_be(raw);
    /* Pressure measurement: oss=0, wait at least 4.5 ms. */
    ret = write_reg(0xf4, 0x34);
    if (ret)
        return ret;
    usleep_range(5000, 6000);
    ret = read_regs(0xf6, raw, 3);
    if (ret)
        return ret;
    up = (((u32)raw[0] << 16) | ((u32)raw[1] << 8) | raw[2]) >> 8;
    return bmp180_calculate(&cal, ut, up, data);
}

static long device_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
    struct gy68_data data = {0};
    int ret;
    if (cmd != MY_IOCTL_CMD_GET_DATA)
        return -ENOTTY;
    /* Serialize complete conversions, not just individual I2C transfers. */
    if (mutex_lock_interruptible(&sensor_lock))
        return -ERESTARTSYS;
    ret = measure(&data);
    mutex_unlock(&sensor_lock);
    if (ret)
        return ret;
    if (copy_to_user((void __user *)arg, &data, sizeof(data)))
        return -EFAULT;
    return 0;
}

static int device_open(struct inode *inode, struct file *filp)
{
    return nonseekable_open(inode, filp);
}

static const struct file_operations my_fops = {
    .owner = THIS_MODULE,
    .open = device_open,
    .unlocked_ioctl = device_ioctl,
    .llseek = no_llseek,
};

static int __init device_init(void)
{
    struct i2c_adapter *adapter;
    u8 id;
    int ret;
    adapter = i2c_get_adapter(bus);
    if (!adapter)
        return -ENODEV;
    if (!i2c_check_functionality(adapter, I2C_FUNC_I2C)) {
        i2c_put_adapter(adapter);
        return -EOPNOTSUPP;
    }
    /* Reserve address via a dummy client; this module performs the I/O.
     * No BMP180 auto-binding, platform_driver or DT overlay is needed.
     */
    sensor = i2c_new_dummy_device(adapter, 0x77);
    i2c_put_adapter(adapter);
    if (IS_ERR(sensor))
        return PTR_ERR(sensor);
    ret = read_regs(0xd0, &id, 1);
    if (ret)
        goto err_sensor;
    if (id != 0x55) {
        pr_err("devtest: expected chip ID 0x55, got 0x%02x\n", id);
        ret = -ENODEV;
        goto err_sensor;
    }
    ret = load_calibration();
    if (ret)
        goto err_sensor;
    devt = MKDEV(major, 0);
    ret = register_chrdev_region(devt, 1, "gy68_test");
    if (ret)
        goto err_sensor;
    cdev_init(&my_cdev, &my_fops);
    my_cdev.owner = THIS_MODULE;
    ret = cdev_add(&my_cdev, devt, 1);
    if (ret)
        goto err_region;
    pr_info("devtest: GY68 ready, bus=%d addr=0x77 ID=0x55 major=%u minor=0\n",
            bus, major);
    return 0;
err_region:
    unregister_chrdev_region(devt, 1);
err_sensor:
    pr_err("devtest: init failed (%d)\n", ret);
    i2c_unregister_device(sensor);
    return ret;
}

static void __exit device_exit(void)
{
    cdev_del(&my_cdev);
    unregister_chrdev_region(devt, 1);
    i2c_unregister_device(sensor);
    pr_info("devtest: GY68 removed\n");
}
module_init(device_init);
module_exit(device_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("GY-68 BMP180 educational ioctl test without sensor DT node");
