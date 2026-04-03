#ifndef __CONFIGURATION_H
#define __CONFIGURATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

struct config_websocket
{
    char url[50];
    char token[256];
};

struct config_mqtt
{
    char hostname[32];           /*!< Hostname, to set ipv4 pass it as string) */
    char client_id[80];          /*!< *MQTT* client identifier */
    char username[36];           /*!< *MQTT* username */
    char password[48];           /*!< *MQTT* password */
};

struct config_activate
{
    char     act_code[8];
    char     act_message[32];
    bool     act_challenging;
    char     act_challenge[40];
};

struct config_fw
{
    char     version[12];
    char     url[128];          /*!< 需要大于云端返回的固件下载地址长度 */
};

struct config_smartbot
{
    char     version[12];
    uint8_t  volume;
    uint8_t  format_spk;
    uint8_t  mic_dB;
};

struct config
{
    struct config_mqtt mqtt;
    struct config_websocket websocket;
    struct config_activate activate;
    struct config_fw ota_882h;
    struct config_fw ota_8006;
    struct config_smartbot sbot;
};

extern struct config CFG;

#ifdef __cplusplus
}
#endif

#endif /* __CONFIGURATION_H */