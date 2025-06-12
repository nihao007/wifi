#ifndef __OTA_ACTIVATE_H__
#define __OTA_ACTIVATE_H__

#include "ln_types.h"
#include <stdbool.h>


typedef struct {
    char     mqtt_endpoint[32];
    char     mqtt_client_id[80];
    char     mqtt_username[36];
    char     mqtt_password[48];
    char     mqtt_publish_topic[24];
    char     mqtt_subscribe_topic[24];

    int64_t  ser_timestamp;
    int      ser_timezone_offset;

    char     firmware_ver[12];
    char     firmware_url[64];

    bool     has_act_challenge;
    char     act_code[8];
    char     act_message[32];
    char     act_challenge[40]; 
} http_post_rsp_t;


http_post_rsp_t *get_http_post_result(void);
char *get_act_code(void);

bool  is_device_activated(void);
int   http_check_version(char *url_str);
int   ota_activate(char *url);



#endif /* __OTA_ACTIVATE_H__ */

