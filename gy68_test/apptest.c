#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include "my_ioctl.h"

int main(void)
{
    struct gy68_data data;
    int fd = open("/dev/mydev", O_RDONLY);
    if (fd < 0) {
        perror("open /dev/mydev");
        return EXIT_FAILURE;
    }
    if (ioctl(fd, MY_IOCTL_CMD_GET_DATA, &data) < 0) {
        perror("ioctl GET_DATA");
        close(fd);
        return EXIT_FAILURE;
    }
    printf("Temperature: %.1f C\n", data.temperature / 10.0);
    printf("Pressure   : %d Pa (%.2f hPa)\n", data.pressure, data.pressure / 100.0);
    close(fd);
    return EXIT_SUCCESS;
}
