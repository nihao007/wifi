#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include "uart.h"
#include "misc.h"
#include "protocol.h"

#define FLASH_DOWNLOAD_EACH_SIZE (1 * 1024)

static char const *uart_dev = NULL;
static void *uart_priv      = NULL;

static char const *bootfile = NULL;
static char const *fwfile   = NULL;
static uint32_t offset      = 0;

int ota_with_fs(const char *file_boot, const char *file_fw, uint32_t offset)
{
    uint8_t buff[FLASH_DOWNLOAD_EACH_SIZE];
    uint8_t *boot_data = NULL;
    uint32_t file_boot_len, file_fw_len;
    uint32_t xfer_len;
    int fd_boot = -1, fd_fw = -1;
    int ret = -1;

    /* read the boot data */
    fd_boot = open(file_boot, O_RDONLY);
    VERIFY_RETURN_ERR(fd_boot >= 0, -1, "BOOT file open failed\r\n");
    file_boot_len = lseek(fd_boot, 0, SEEK_END);
    lseek(fd_boot, 0, SEEK_SET);
    boot_data = (uint8_t *)malloc(file_boot_len);
    if (NULL == boot_data)
    {
        ERR("BOOT data malloc failed\r\n");
        goto __ERROR;
    }
    read(fd_boot, boot_data, file_boot_len);

    /* get the firmware size */
    fd_fw = open(file_fw, O_RDONLY);
    VERIFY_RETURN_ERR(fd_fw >= 0, -1, "FW file open failed\r\n");
    file_fw_len = lseek(fd_fw, 0, SEEK_END);
    lseek(fd_fw, 0, SEEK_SET);

    if (proto_download_start(5000, boot_data, offset, file_fw_len, FLASH_DOWNLOAD_EACH_SIZE))
    {
        ERR("download start failed\r\n");
        goto __ERROR;
    }
    while (file_fw_len > 0)
    {
        xfer_len = MIN(file_fw_len, FLASH_DOWNLOAD_EACH_SIZE);
        if (read(fd_fw, buff, xfer_len) < 0)
        {
            ERR("read file failed\r\n");
            goto __ERROR;
        }
        if (proto_download_data(buff, xfer_len))
        {
            ERR("download data failed\r\n");
            goto __ERROR;
        }
        file_fw_len -= xfer_len;
    }
    if (proto_download_finish())
    {
        ERR("download finish failed\r\n");
        goto __ERROR;
    }
    ret = 0;
__ERROR:
    if (fd_boot >= 0) close(fd_boot);
    if (fd_fw >= 0) close(fd_fw);
    if (boot_data) free(boot_data);
    return ret;
}

static bool uart_ops_open(void) { return uart_open(uart_dev, &uart_priv); }
static void uart_ops_close(void) { return uart_close(uart_priv); }
static int uart_ops_read(void *buff, size_t len, size_t timeout_ms) { return uart_read(buff, len, uart_priv, timeout_ms); }
static int uart_ops_write(const void *buff, size_t len, size_t timeout_ms) { return uart_write(buff, len, uart_priv, timeout_ms); }
static int uart_ops_ioctl(uint32_t cmd, void *buff) { return uart_ioctl(cmd, buff, uart_priv); }

device_ops_t uart_ops =
{
    .open = uart_ops_open,
    .close = uart_ops_close,
    .read = uart_ops_read,
    .write = uart_ops_write,
    .ioctl = uart_ops_ioctl,
};

static void on_progress(uint32_t curr, uint32_t total)
{
    static time_t start_time = 0;
    static uint32_t last_total = 0;

    if (total != last_total) {
        start_time = time(NULL);
        last_total = total;
    }

    double percent = (double)curr / (total ? total : 1);
    int bar_width = 40;
    int pos = (int)(bar_width * percent);

    time_t now = time(NULL);
    int elapsed = (int)(now - start_time);
    int eta = (curr > 0 && curr < total) ? (int)(elapsed * (total - curr) / curr) : 0;

    printf("\r[");
    for (int i = 0; i < bar_width; ++i) {
        if (i < pos) printf("=");
        else if (i == pos) printf(">");
        else printf(" ");
    }
    printf("] %3d%% %d/%d", (int)(percent * 100), curr, total);

    if (curr > 0 && elapsed > 0) {
        double speed = curr / (double)elapsed;
        printf(" | %.2f/s", speed);
        if (curr < total)
            printf(" | ETA: %ds", eta);
        else
            printf(" | Time: %ds", elapsed);
    }

    fflush(stdout);
    if (curr == total) printf("\r\n");
}

static void usage(const char *prog)
{
    printf("Usage         : %s <port> <bootfile> <fwfile> <offset>\r\n", prog);
    printf("  port        : port\r\n");
    printf("  bootfile    : boot file\r\n");
    printf("  fwfile      : fw file\r\n");
    printf("  offset      : offset\r\n");
    printf("\r\n");
}

int main(int argc, char **argv)
{
    if (argc != 5) {
        usage(argv[0]);
        return -1;
    }

    uart_dev = argv[1];
    bootfile = argv[2];
    fwfile   = argv[3];
    offset   = atoi(argv[4]);

    INFO("UART port: %s\r\n", uart_dev);
    INFO("Boot file: %s\r\n", bootfile);
    INFO("FW file: %s\r\n", fwfile);
    INFO("Offset: %d\r\n", offset);

    VERIFY_RETURN_ERR(uart_ops.open(), -1, "UART open failed\r\n");
    proto_register_ops(uart_ops);
    proto_on_progress(on_progress);
    ota_with_fs(bootfile, fwfile, offset);
    uart_ops.close();

    return 0;
}
