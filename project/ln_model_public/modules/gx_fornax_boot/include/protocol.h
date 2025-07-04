#ifndef __PROTOCOL_AUTO_H__
#define __PROTOCOL_AUTO_H__

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define dev_open()                          dev_op.open ()
#define dev_close()                         dev_op.close()
#define dev_read(buff, len, timeout)        dev_op.read (buff, len, timeout)
#define dev_write(buff, len, timeout)       dev_op.write(buff, len, timeout)
#define dev_ioctl(cmd, buff)                dev_op.ioctl(cmd, buff)

typedef struct device_operation
{
    bool (*open )(void);
    void (*close)(void);
    int  (*read )(void *buff, size_t len, size_t timeout_ms);
    int  (*write)(const void *buff, size_t len, size_t timeout_ms);
    int  (*ioctl)(uint32_t cmd, void *buff);
}
device_ops_t;

void proto_register_ops(device_ops_t ops);
void proto_on_progress(void (*cb)(uint32_t curr, uint32_t total));
int proto_download_start(size_t handshake_timeout, uint8_t *boot_data, uint32_t offset, uint32_t total_len, uint32_t each_xfer_size);
int proto_download_data(uint8_t *data, uint32_t len);
int proto_download_finish(void);

#endif
