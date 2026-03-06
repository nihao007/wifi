#include <stdarg.h>
#include <stdbool.h>
#include "ln_types.h"
#include "ln_utils.h"
#include "ln_nvds.h"

#include "utils/debug/ln_assert.h"
#include "utils/debug/log.h"
#include "utils/reboot_trace/reboot_trace.h"

#include "proj_config.h"
#include "osal/osal.h"
#include "hal/hal_gpio.h"
#include "serial_async.h"
#include "wifi.h"
#include "wifi_port.h"
#include "xiaozhi/hmac_mgmt.h"
#include "board_info.h"

#define ATE_CMD_FOUND                (0)
#define ATE_CMD_NOT_FOUND            (-1)
#define ATE_CMD_PRINT(fmt, ...)      ln_ty_ate_printf(fmt, ##__VA_ARGS__)

static uint8_t at_cmd_echo_en = 1; 
static OS_Queue_t g_uart_rx_queue;

#define LN_AT_PRINTF_BUF_SIZE   (128)
static char *s_at_log_buff = NULL;

#define LN_CMD_LINE_BUF_SIZE    (128)
static uint8_t *sg_ate_cli_cmd_buff = NULL;

typedef struct cmd_tbl_s
{
    char *name;        /* Command Name */
    int maxargs;       /* maximum number of arguments */
    int (*cmd)(struct cmd_tbl_s *, int, const char *);
    char *usage;       /* Usage message	(short) */
} cmd_tbl_t;

typedef struct uart_blob
{
    uint8_t *data;
    uint16_t size;
}
uart_blob_t;

static bool is_ate_complete_cmd(char * cmd_str);
void ln_ty_ate_printf(const char *format, ...);

static int do_at_gmr(cmd_tbl_t *cmd, int argc, const char *line)
{
    (void)(argc);
    (void)(cmd);
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", line);
    }
    
    ln_ty_ate_printf("\r\nOK\r\n");
    return 0;
}

static int do_ate0(cmd_tbl_t *cmd, int argc, const char *line)
{
    (void)(argc);
    (void)(cmd);
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", line);
    }
    
    at_cmd_echo_en = 0;
    ln_ty_ate_printf("\r\nOK\r\n");
    return 0;
}

static int do_ate1(cmd_tbl_t *cmd, int argc, const char *line)
{
    (void)(argc);
    (void)(cmd);
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", line);
    }
    
    at_cmd_echo_en = 1;
    ln_ty_ate_printf("\r\nOK\r\n");
    return 0;
}

static int do_ate_ok(cmd_tbl_t *cmd, int argc, const char *line)
{
    LOG(LOG_LVL_INFO, "raw data:\r\n%s\r\n", line);
    (void)(argc);
    (void)(cmd);
    char *str = NULL;
    char *_line = NULL;

    //AT+ATE_OK=1\r\n
    //AT+ATE_OK?\r\n

    if ((str = strstr(line, "AT+ATE_OK")) != NULL) {
        _line = str + strlen("AT+ATE_OK");
    } else {
        return -1;
    }
    
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", str);
    }
    
    is_ate_complete_cmd(_line);
    return 0;
}

static int do_pvtcmd(cmd_tbl_t *cmd, int argc, const char *line)
{
    LOG(LOG_LVL_INFO, "raw data:\r\n%s\r\n", line);
    (void)(argc);
    (void)(cmd);
    char *str = NULL;
    char *_line = NULL;

    //AT+PVTCMD=XTAL_CAP,3\r\n
    //AT+PVTCMD=TX_POWER_GN,-3\r\n

    if ((str = strstr(line, "AT+PVTCMD=")) != NULL) {
        _line = str + strlen("AT+PVTCMD=");
    } else {
        return -1;
    }
    
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", str);
    }

    if(0 != wifi_private_command((char *)_line)) {
        LOG(LOG_LVL_ERROR, "send pvtcmd failed!\r\n");
    }

    ln_ty_ate_printf("\r\nOK\r\n");

    return 0;
}

static int do_reboot(cmd_tbl_t *cmd, int argc, const char *line)
{
    LOG(LOG_LVL_INFO, "raw data:\r\n%s\r\n", line);
    (void)(argc);
    (void)(cmd);
    char *str = NULL;

    //AT+RST\r\n
    //AT+REBOOT\r\n

    if (((str = strstr(line, "AT+RST"))    != NULL) || \
        ((str = strstr(line, "AT+REBOOT")) != NULL))
    {
        if (at_cmd_echo_en) {
            ln_ty_ate_printf("%s\r\n", str);
        }

        ln_ty_ate_printf("OK\r\n");
        OS_MsDelay(300);
        ln_chip_reboot();
        
    } else {
        return -1;
    }

    return 0;
}

static bool num_key_parse(char * cmd_str)
{
    char *ser_num = NULL;
    char *lic_key = NULL;

    //AT+SER_KEY="11223344556677889900112233445566","11223344556677889900112233445566"\r\n
    //AT+SER_KEY?\r\n
    if ((ser_num = strstr(cmd_str, "=\"")) != NULL)
    {
        lic_key = strstr(cmd_str, "\",\"");
        ser_num += 2;
        ser_num[32] = '\0';
        lic_key += 3;
        lic_key[32] = '\0';

        if (!is_license_key_valid()) {
            ln_set_serial_number(ser_num);
            ln_set_license_key(lic_key);
        } else {
            LOG(LOG_LVL_ERROR, "License key already exists in OTP!!!\r\n");
        }
    }
    else if (strstr(cmd_str, "?") != NULL)
    {
        ln_ty_ate_printf("+SER_NUM:%s\r\n", ln_get_serial_number());
        ln_ty_ate_printf("+LIC_KEY:%s\r\n", ln_get_license_key());
    }

    ln_ty_ate_printf("OK\r\n");
    return true;
}

static bool mac_parse(char * cmd_str)
{
    //AT+MAC?\r\n
    if (strstr(cmd_str, "?") != NULL) {
        ln_ty_ate_printf("+MAC:%s\r\n", get_device_id_str());
    }

    ln_ty_ate_printf("OK\r\n");
    return true;
}


static int do_ser_key(cmd_tbl_t *cmd, int argc, const char *line)
{
    LOG(LOG_LVL_INFO, "raw data:\r\n%s\r\n", line);
    (void)(argc);
    (void)(cmd);
    char *str = NULL;
    char *_line = NULL;

    if ((str = strstr(line, "AT+SER_KEY")) != NULL) {
        _line = str + strlen("AT+SER_KEY");
    } else {
        return -1;
    }
    
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", str);
    }
    
    num_key_parse(_line);
    return 0;
}

static int do_mac(cmd_tbl_t *cmd, int argc, const char *line)
{
    LOG(LOG_LVL_INFO, "raw data:\r\n%s\r\n", line);
    (void)(argc);
    (void)(cmd);
    char *str = NULL;
    char *_line = NULL;

    if ((str = strstr(line, "AT+MAC")) != NULL) {
        _line = str + strlen("AT+MAC");
    } else {
        return -1;
    }
    
    if (at_cmd_echo_en) {
        ln_ty_ate_printf("%s\r\n", str);
    }
    
    mac_parse(_line);
    return 0;
}

static const cmd_tbl_t sg_cmd_list[] = {
    {"AT+GMR",     1, do_at_gmr,     "Usage...",},
    {"ATE0",       1, do_ate0,       "Usage...",},
    {"ATE1",       1, do_ate1,       "Usage...",},
    {"AT+ATE_OK",  1, do_ate_ok,     "Usage...",},
    {"AT+PVTCMD",  1, do_pvtcmd,     "Usage...",    },

    {"AT+RST",     1, do_reboot,     "Usage...",},
    {"AT+REBOOT",  1, do_reboot,     "Usage...",},
    {"AT+SER_KEY", 1, do_ser_key,    "Usage...",},
    {"AT+MAC",     1, do_mac,        "Usage...",},
};

static const cmd_tbl_t *find_cmd (const char *cmd)
{
    const cmd_tbl_t *cmdtp = NULL;
    unsigned int i;

    for (i = 0; i < (sizeof(sg_cmd_list) / sizeof(sg_cmd_list[0])); i++) {
        cmdtp = &sg_cmd_list[i];
        if (strncasecmp(cmd, cmdtp->name, strlen(cmdtp->name)) == 0) {
            return cmdtp;   /* full match */
        }
    }
    return NULL;
}

static int ate_cmd_line_parser(const char *line)
{
    int ret = ATE_CMD_FOUND;
    cmd_tbl_t *cmdtp;

    /* Look up command in command table */
    if ((cmdtp = (cmd_tbl_t *)find_cmd(line)) == 0) {
        // LOG(LOG_LVL_ERROR, "Unknown command: %s\r\n", line);
        ret = ATE_CMD_NOT_FOUND;
    } else if (cmdtp->cmd) {
        (cmdtp->cmd)(cmdtp, 0, line);
    }
    return ret;
}

static bool is_ate_complete_cmd(char * cmd_str)
{
    char *str = cmd_str;

    int8_t xtal_cap = 0, tx_power = 0;
    int8_t b_comp[4] = {0}, gn_comp[4] = {0};

    if (strstr(str, "=1") != NULL)
    {
        extern int ate_is_calibrated_xtal_cap(void);
        extern int ate_is_calibrated_txpower_b(void);
        extern int ate_is_calibrated_txpower_gn(void);

        extern int ate_get_xtalcap_offset (int8_t *xtal_cap);
        extern int ate_get_txpower_b_gn_ch_offset (int8_t *tx_pwr_b, int8_t *tx_pwr_gn);

        ate_get_xtalcap_offset(&xtal_cap);
        ate_get_txpower_b_gn_ch_offset(&b_comp[0], &gn_comp[0]);

        /* 1. save to nvds(flash) */
        //1.1 save XTAL_CAP
        if (ate_is_calibrated_xtal_cap()) {
            ln_nvds_set_xtal_comp_val(xtal_cap);
        }

        //1.2 save TX_POWER
        if (ate_is_calibrated_txpower_b()) {
            LOG(LOG_LVL_INFO, "b_comp0=%d, b_comp1=%d, b_comp2=%d, b_comp3=0x%02X\r\n", b_comp[0], b_comp[1], b_comp[2], b_comp[3]);
            ln_nvds_set_tx_power_b_low_mid_hi_comp(b_comp[0], b_comp[1], b_comp[2], b_comp[3]);
        }
        if (ate_is_calibrated_txpower_gn()) {
            LOG(LOG_LVL_INFO, "gn_comp0=%d, gn_comp1=%d, gn_comp2=%d, gn_comp3=0x%02X\r\n", gn_comp[0], gn_comp[1], gn_comp[2], gn_comp[3]);
            ln_nvds_set_tx_power_gn_low_mid_hi_comp(gn_comp[0], gn_comp[1], gn_comp[2], gn_comp[3]);
        }

        //1.3 save ATE result
        //('S'=ate_successful, 'F'=ate_failed)
        ln_nvds_set_ate_result('S');
    }
    else if (strstr(str, "?") != NULL)
    {
        int8_t val[4] = {0};
        int8_t _val = 0;

        ln_nvds_get_xtal_comp_val((uint8_t *)&_val);
        ln_at_printf("+XTAL_COMP:%d\r\n", _val);
        ln_nvds_get_tx_power_comp((uint8_t *)&_val);
        ln_at_printf("+TXPOWER_COMP:%d\r\n", _val);
        ln_nvds_get_tx_power_b_comp((uint8_t *)&_val);
        ln_at_printf("+TXPOWER_B_COMP:%d\r\n", _val);
        ln_nvds_get_tx_power_gn_comp((uint8_t *)&_val);
        ln_at_printf("+TXPOWER_GN_COMP:%d\r\n", _val);

        ln_nvds_get_tx_power_b_low_mid_hi_comp((uint8_t *)&val[0], (uint8_t *)&val[1], (uint8_t *)&val[2], (uint8_t *)&val[3]);
        ln_at_printf("+TXPOWER_B_LOW_CH_COMP:%d\r\n", val[0]);
        ln_at_printf("+TXPOWER_B_MID_CH_COMP:%d\r\n", val[1]);
        ln_at_printf("+TXPOWER_B_HIGH_CH_COMP:%d\r\n", val[2]);

        ln_nvds_get_tx_power_gn_low_mid_hi_comp((uint8_t *)&val[0], (uint8_t *)&val[1], (uint8_t *)&val[2], (uint8_t *)&val[3]);
        ln_at_printf("+TXPOWER_GN_LOW_CH_COMP:%d\r\n", val[0]);
        ln_at_printf("+TXPOWER_GN_MID_CH_COMP:%d\r\n", val[1]);
        ln_at_printf("+TXPOWER_GN_HIGH_CH_COMP:%d\r\n", val[2]);
    } else {
        ln_nvds_set_ate_result('F');
    }

    /* 2.Response to instrument: OK\r\n */
    ln_ty_ate_printf("OK\r\n");

    return true;
}

static void ate_cli_thr_entry(void *arg)
{
    (void)(arg);
    uint8_t ch;
    uint16_t counter = 0;

    LOG(LOG_LVL_INFO, "[%s:%d] start\r\n", __func__, __LINE__);

    while(1)
    {
        uart_blob_t blob = {0};
        if (OS_OK == OS_QueueReceive(&g_uart_rx_queue, &blob, OS_WAIT_FOREVER))
        {
            for (int i = 0; i < blob.size; i++)
            {
                ch = blob.data[i];
                if ((isprint(ch) || (ch == '\n') || (ch == '\r')))
                {
                    sg_ate_cli_cmd_buff[counter++] = ch;
                    if (counter >= LN_CMD_LINE_BUF_SIZE) {
                        counter = 0;
                        continue;
                    }

                    if (ch == '\n')
                    {
                        sg_ate_cli_cmd_buff[counter]   = '\0';

                        sg_ate_cli_cmd_buff[counter-1] = '\0'; //rm \n
                        sg_ate_cli_cmd_buff[counter-2] = '\0'; //rm \r

                        if (ATE_CMD_NOT_FOUND == ate_cmd_line_parser((const char *)sg_ate_cli_cmd_buff)) {
                            LOG(LOG_LVL_INFO, "[%s:%d] cli undefined command!\r\n", __func__, __LINE__);
                        }

                        counter = 0;
                        memset(sg_ate_cli_cmd_buff, 0x0, LN_CMD_LINE_BUF_SIZE);
                    }
                }
            }
        }
    }
}

static size_t ln_at_vprintf(const char *format, va_list args)
{
    uint32_t len = 0;
    int      ret = 0;

    len = vsnprintf(s_at_log_buff, LN_AT_PRINTF_BUF_SIZE, format, args);
    ret = uart_sync_write((uint8_t *)s_at_log_buff, len);
    return ret;
}

void ln_ty_ate_printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    ln_at_vprintf(format, args);
    va_end(args);
}

static void ln_serial_rx_callbcak(uint8_t *data, uint16_t size)
{
    uart_blob_t blob = {.data = data, .size = size};
    OS_QueueSend(&g_uart_rx_queue, &blob, 0);
}

int cli_license_check(void)
{
    static OS_Thread_t ate_cli_thr = { 0 };

    if (is_license_key_valid()) return -1;

    LOG(LOG_LVL_INFO, "[%s:%d] license key is invalid, start to activate\r\n", __func__, __LINE__);

    wlib_pvtcmd_output_cb_set(ln_at_vprintf);

    s_at_log_buff = (char *)OS_Malloc(LN_AT_PRINTF_BUF_SIZE);
    LN_ASSERT(s_at_log_buff);
    sg_ate_cli_cmd_buff = (uint8_t *)OS_Malloc(LN_CMD_LINE_BUF_SIZE);
    LN_ASSERT(sg_ate_cli_cmd_buff);

    uart_aysnc_init();
    uart_async_on_incoming_data(ln_serial_rx_callbcak);

    LN_ASSERT(OS_OK == OS_QueueCreate(&g_uart_rx_queue, 16, sizeof(uart_blob_t)));
    LN_ASSERT(OS_OK == OS_ThreadCreate(&ate_cli_thr, "cli", ate_cli_thr_entry, NULL, OS_PRIORITY_NORMAL, 4*512));
    return 0;
}
