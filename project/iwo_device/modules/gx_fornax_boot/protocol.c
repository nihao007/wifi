#include <stdlib.h>
#include <string.h>
#include "misc.h"
#include "porting.h"
#include "protocol.h"

#define FORNAX_ROM_BAUDRATE 230400
#define FORNAX_STAGE1_BAUDRATE 1000000

struct boot_header
{
    unsigned int    magic;
    unsigned short  version;
    unsigned short  chip_id;

    unsigned int    stage1_len;
    unsigned int    stage1_load_addr;
    unsigned int    stage2_load_addr;
    unsigned int    stage2_len;
    unsigned int    stage1_crc;
    unsigned int    stage2_checksum;
};

struct proto_ota_ctx
{
    uint32_t offset;
    uint32_t total_len;
    uint32_t xfer_len;
    uint32_t crc;
};

struct proto_boot_ctx
{
    uint32_t total_len;
    uint32_t xfer_len;
};

static device_ops_t dev_op;
static struct proto_ota_ctx ota_ctx;
static struct proto_boot_ctx boot_ctx;
static void (*on_progress)(uint32_t curr, uint32_t total);

static void show_boot_header(struct boot_header *header)
{
    VERIFY_RETURN_ERR(header,, "Header is NULL\r\n");
    DBG("Magic            : %x\r\n", header->magic);
    DBG("Version          : %x\r\n", header->version);
    DBG("Chip_id          : %x\r\n", header->chip_id);
    DBG("Stage1_len       : %x\r\n", header->stage1_len);
    DBG("Stage1_load_addr : %x\r\n", header->stage1_load_addr);
    DBG("Stage1_crc       : %x\r\n", header->stage1_crc);
    DBG("Stage2_len       : %x\r\n", header->stage2_len);
    DBG("Stage2_load_addr : %x\r\n", header->stage2_load_addr);
    DBG("Stage2_checksum  : %x\r\n", header->stage2_checksum);
}

static int waiting(const char *str, size_t timeout)
{
    int ret, index = 0;
    int len = strlen(str);
    char c;
    while (len) {
        ret = dev_read(&c, 1, timeout);
        if (ret != 1) RETURN_ERR(-1, "Wait for string %s timeout\r\n", str);
        if (c == str[index]) index++;
        else if (c == str[0]) index = 1;
        else index = 0;
        if (index == len) break;
    }
    return 0;
}

static int transmit(const char *cmd, int len)
{
    return (len == dev_write(cmd, len, 0)) ? 0 : -1;
}

static int transmit_string(const char *str)
{
    return transmit(str, strlen(str));
}

int _transmit_cmd(const char *cmd, const char *ack)
{
    uint8_t len = strlen(cmd);

    VERIFY_RETURN(!transmit((const char *)&len, sizeof(len)), -1);
    VERIFY_RETURN(!transmit(cmd, len), -2);
    if (ack) VERIFY_RETURN(!waiting(ack, IOCTL_WAIT_FOREVER), -3);

    return 0;
}
#define _GET_OVERRIDE(_1, _2, OVERRIDE_FUNC, ...) OVERRIDE_FUNC
#define _transmit_cmd_1(cmd)        _transmit_cmd(cmd, "ACK")
#define _transmit_cmd_2(cmd, ack)   _transmit_cmd(cmd, ack)
#define transmit_cmd(...) _GET_OVERRIDE(__VA_ARGS__, _transmit_cmd_2, _transmit_cmd_1)(__VA_ARGS__)

static int proto_process_rom_cmd_info(void)
{
    struct peri_cmd_info { uint32_t version; } info = {0};
    uint8_t len = 0;

    VERIFY_RETURN(!transmit_cmd("INFO"), -1);
    VERIFY_RETURN(1 == dev_read(&len, 1, IOCTL_WAIT_FOREVER), -2);
    VERIFY_RETURN(len == sizeof(struct peri_cmd_info), -3);
    VERIFY_RETURN(sizeof(struct peri_cmd_info) == dev_read(&info, sizeof(struct peri_cmd_info), IOCTL_WAIT_FOREVER), -4);
    INFO("[ ROM ] Version : %x\r\n", info.version);
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -5);

    return 0;
}

static int proto_process_rom_cmd_id(void)
{
    uint8_t len = 0;
    char buff[32];

    VERIFY_RETURN(!transmit_cmd("ID"), -1);
    VERIFY_RETURN(sizeof(uint8_t) == dev_read(&len, sizeof(uint8_t), IOCTL_WAIT_FOREVER), -2);
    VERIFY_RETURN(len == dev_read(buff, len, IOCTL_WAIT_FOREVER), -3);
    INFO("[ ROM ] Chip : %.*s\r\n", len, buff);
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -4);

    return 0;
}

static int proto_process_rom_cmd_config(void)
{
    struct peri_cmd_rom_config { uint32_t uart_baud; } config = { .uart_baud = FORNAX_ROM_BAUDRATE, };

    VERIFY_RETURN(!transmit_cmd("CONFIG"), -1);
    VERIFY_RETURN(!transmit((const char *)&config.uart_baud, sizeof(uint32_t)), -2);
    VERIFY_RETURN(!dev_ioctl(IOCTL_CMD_UART_SET_BAUDRATE, (void *)&config.uart_baud), -3);
    VERIFY_RETURN(!waiting("start", IOCTL_WAIT_FOREVER), -4);
    VERIFY_RETURN(!transmit_string("recv"), -5);
    VERIFY_RETURN(!waiting("stopSUCC", IOCTL_WAIT_FOREVER), -6);

    return 0;
}

static int proto_process_rom_cmd_start(uint32_t stage1_load_addr, const uint8_t *stage1_data, uint32_t stage1_len, uint32_t stage1_crc)
{
    struct peri_cmd_start_body_v1
    {
        uint32_t stage1_len;
        uint32_t stage1_load_addr;
        uint32_t stage1_crc;
    } body = { stage1_len, stage1_load_addr, stage1_crc, };
    struct peri_cmd_start_header { uint32_t version; uint32_t body_len; } header = { 1, sizeof(struct peri_cmd_start_body_v1) };

    VERIFY_RETURN(!transmit_cmd("START"), -3);
    VERIFY_RETURN(!transmit((const char *)&header, sizeof(struct peri_cmd_start_header)), -4);
    VERIFY_RETURN(!waiting("HEAD", IOCTL_WAIT_FOREVER), -5);

    VERIFY_RETURN(!transmit((const char *)&body, sizeof(struct peri_cmd_start_body_v1)), -6);
    VERIFY_RETURN(!waiting("BODY", IOCTL_WAIT_FOREVER), -7);
    VERIFY_RETURN(!transmit((const char *)stage1_data, stage1_len), -8);
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -9);

    return 0;
}

static int proto_process_rom_cmd_boot(void)
{
    VERIFY_RETURN(!transmit_cmd("BOOT"), -1);
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -2);
    return 0;
}

static int proto_process_wait_stage1_bootup(void)
{
    VERIFY_RETURN(!waiting("SPL", IOCTL_WAIT_FOREVER), -1);
    VERIFY_RETURN(!transmit_string("ACK"), -2);
    INFO("[STAGE1] Boot up succeed\r\n");
    return 0;
}

static int proto_process_stage1_cmd_get_version(void)
{
    uint8_t len;
    struct peri_cmd_get_version { uint32_t version; } gv;

    VERIFY_RETURN(!transmit_cmd("GET_VERSION"), -1);
    VERIFY_RETURN(1 == dev_read(&len, 1, IOCTL_WAIT_FOREVER), -2);
    VERIFY_RETURN(len == sizeof(struct peri_cmd_get_version), -3);
    VERIFY_RETURN(len == dev_read(&gv, len, IOCTL_WAIT_FOREVER), -4);
    INFO("[STAGE1] Version : %x\r\n", gv.version);
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -5);

    return 0;
}

static int proto_process_stage1_cmd_spl_config(void)
{
    union peri_cmd_spl_config
    {
        uint32_t v[4];
        struct { uint32_t baudrate; uint32_t reserved[3]; } uart;
        struct { uint32_t reserved[4]; } usb;
    } sc = { .uart.baudrate = FORNAX_STAGE1_BAUDRATE, };
    uint8_t len = sizeof(union peri_cmd_spl_config);

    VERIFY_RETURN(!transmit_cmd("SPL_CONFIG"), -1);
    VERIFY_RETURN(!transmit((const char *)&len, sizeof(len)), -2);
    VERIFY_RETURN(!transmit((const char *)&sc, len), -3);
    VERIFY_RETURN(!dev_ioctl(IOCTL_CMD_UART_SET_BAUDRATE, (void *)&sc.uart.baudrate), -4);
    VERIFY_RETURN(!waiting("CONFIG", IOCTL_WAIT_FOREVER), -5);
    VERIFY_RETURN(!transmit_string("OK"), -6);
    VERIFY_RETURN(!waiting("DONESUCC", IOCTL_WAIT_FOREVER), -1);

    return 0;
}

static int proto_process_stage1_cmd_download_stage2(uint32_t stage2_load_addr, const uint8_t *stage2_data, uint32_t stage2_len, uint32_t stage2_crc, uint32_t each_xfer_size)
{
    uint32_t xfer_len = 0;
    struct peri_cmd_download_stage2
    {
        uint32_t stage2_load_addr;
        uint32_t stage2_len;
        uint32_t stage2_crc;
        uint32_t each_xfer_size;
    }
    ds = { stage2_load_addr, stage2_len, stage2_crc, each_xfer_size, };

    VERIFY_RETURN(!transmit_cmd("DOWNLOAD_STAGE2"), -1);
    VERIFY_RETURN(!transmit((const char *)&ds, sizeof(struct peri_cmd_download_stage2)), -2);

    boot_ctx.total_len = stage2_len;
    boot_ctx.xfer_len = 0;
    while (boot_ctx.xfer_len < boot_ctx.total_len)
    {
        VERIFY_RETURN(!waiting("GOON", IOCTL_WAIT_FOREVER), -3);
        xfer_len = MIN(each_xfer_size, boot_ctx.total_len - boot_ctx.xfer_len);
        VERIFY_RETURN(!transmit((const char *)stage2_data + boot_ctx.xfer_len, xfer_len), -4);
        boot_ctx.xfer_len += xfer_len;
        if (on_progress) on_progress(boot_ctx.xfer_len, boot_ctx.total_len);
    }
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -5);
    return 0;
}

static int proto_process_wait_stage2_bootup(void)
{
    VERIFY_RETURN(!waiting("BOOT", IOCTL_WAIT_FOREVER), -1);
    VERIFY_RETURN(!transmit_string("ACK"), -2);
    INFO("[STAGE2] Boot up succeed\r\n");
    return 0;
}

static int proto_process_rom_handshake(size_t timeout)
{
    unsigned char send_char = 0xef;
    uint32_t baud = FORNAX_ROM_BAUDRATE;

    dev_ioctl(IOCTL_CMD_UART_SET_BAUDRATE, (void *)&baud);

    for (size_t i = 0; i < timeout; i += 100)
    {
        if (!waiting("brc ok", IOCTL_WAIT_NONE)) goto __BRC_OK;
        if (transmit((const char *)&send_char, sizeof(send_char))) break;
        nc_msleep(100);
    }
    ERR("Baudrate adaptive interaction failed\r\n");
    return -1;

__BRC_OK:
    VERIFY_RETURN(!transmit_string("ack"), -1);
    INFO("Baudrate adaptive interaction completed\r\n");
    for (size_t i = 0; i < timeout; i += 10)
    {
        VERIFY_RETURN(!transmit_string("HELLO"), -1);
        if (!waiting("HI", IOCTL_WAIT_FOREVER)) goto __HS_OK;
        nc_msleep(10);
    }
    ERR("Handshake failed\r\n");
    return -1;

__HS_OK:
    VERIFY_RETURN(!transmit_string("GO"), -1);
    INFO("Handshake completed\r\n");
    return 0;
}

void proto_register_ops(device_ops_t ops)
{
    dev_op = ops;
}

void proto_on_progress(void (*cb)(uint32_t curr, uint32_t total))
{
    on_progress = cb;
}

int proto_download_start(size_t handshake_timeout, uint8_t *boot_data, uint32_t offset, uint32_t total_len, uint32_t each_xfer_size)
{
    struct boot_header *header = (struct boot_header *)boot_data;
    char cmd[64] = {0};
    ota_ctx = (struct proto_ota_ctx) {
        .offset     = offset,
        .total_len  = total_len,
        .crc        = 0,
        .xfer_len   = 0,
    };

    VERIFY_RETURN_ERR(boot_data, -1, "Boot data is NULL\r\n");

    INFO("Handshake with ROM [1/4]\r\n");
    VERIFY_RETURN_ERR(!proto_process_rom_handshake(handshake_timeout), -1, "ROM handshake failed\r\n");

    INFO("Downloading stage1 [2/4] : \r\n");
    show_boot_header(header);
    VERIFY_RETURN_ERR(!proto_process_rom_cmd_info(), -1, "ROM info failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_rom_cmd_id(), -1, "ROM ID failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_rom_cmd_config(), -1, "ROM config failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_rom_cmd_start(header->stage1_load_addr
                            , boot_data + sizeof(struct boot_header)
                            , header->stage1_len
                            , header->stage1_crc), -1, "ROM start failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_rom_cmd_boot(), -1, "ROM boot failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_wait_stage1_bootup(), -1, "Stage1 bootup failed\r\n");
    INFO("Stage1 bootup completed\r\n");

    INFO("Downloading stage2 [3/4] : \r\n");
    VERIFY_RETURN_ERR(!proto_process_stage1_cmd_get_version(), -1, "Stage1 version failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_stage1_cmd_spl_config(), -1, "Stage1 config failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_stage1_cmd_download_stage2(header->stage2_load_addr
                            , boot_data + sizeof(struct boot_header) + header->stage1_len
                            , header->stage2_len
                            , header->stage2_checksum
                            , each_xfer_size), -1, "Stage2 download failed\r\n");
    VERIFY_RETURN_ERR(!proto_process_wait_stage2_bootup(), -1, "Stage2 bootup failed\r\n");

    INFO("Downloading firmware [4/4] : \r\n");
    sprintf(cmd, "download %d %d %d", offset, total_len, each_xfer_size);
    VERIFY_RETURN_ERR(!transmit_cmd(cmd, "READY"), -1, "Download start failed\r\n");

    return 0;
}

int proto_download_data(uint8_t *data, uint32_t len)
{
    VERIFY_RETURN_ERR(!waiting("START", IOCTL_WAIT_FOREVER), -1, "Read START failed\r\n");
    VERIFY_RETURN_ERR(!transmit((const char *)data, len), -1, "Write data failed\r\n");
    VERIFY_RETURN_ERR(!waiting("FINSH", IOCTL_WAIT_FOREVER), -1, "Read FINSH failed\r\n");
    ota_ctx.crc = crc32(ota_ctx.crc, (const unsigned char *)data, len);
    ota_ctx.xfer_len += len;
    if (on_progress) on_progress(ota_ctx.xfer_len, ota_ctx.total_len);
    return 0;
}

int proto_download_finish(void)
{
    VERIFY_RETURN(!transmit((const char *)&ota_ctx.crc, sizeof(ota_ctx.crc)), -1);
    VERIFY_RETURN(!waiting("SUCC", IOCTL_WAIT_FOREVER), -1);
    INFO("Downloading succeed.\r\n");
    return 0;
}
