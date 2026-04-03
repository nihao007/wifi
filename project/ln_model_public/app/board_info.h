#ifndef __BOARD_INFO_H__
#define __BOARD_INFO_H__

#include "ln_types.h"

#define CONCAT_STR(a, b) a "/" b

//BODY
#define APP_VERSION     "1.0.1"
#define APP_ELF_SHA256  "c8a8ecb6d6fbcda682494d9675cd1ead240ecf38bdde75282a42365a0e396033"
#define BOARD_TYPE      "bread-compact-wifi"
#define BOARD_NAME      "bread-compact-wifi-128x64"
#define BOARD_SSID      "卧室"
#define BOARD_RSSI      -55
#define BOARD_CHANNEL   1
#define BOARD_IP        "192.168.1.11"

//HTTP headers
#define ACT_VERSION      (2) //1 or 2
#define USER_AGENT       CONCAT_STR(BOARD_NAME, APP_VERSION)  //  board_name/firmware_ver
#define ACCEPT_LANGUAGE  "en-US" //"en-US" "en-GB" "zh-CN" "zh-TW" "ja" "ko"
#define CONTENT_TYPE     "application/json"

uint8_t *get_mac_addr(void);

char    *get_device_id_str(void);
char    *get_client_id_str(void);

#endif /* __BOARD_INFO_H__ */

