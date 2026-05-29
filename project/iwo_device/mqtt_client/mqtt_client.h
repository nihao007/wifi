#ifndef _MQTT_DEMO_MUTUAL_H_
#define _MQTT_DEMO_MUTUAL_H_

#include "ln_types.h"

typedef enum 
{
    MQTT_CLI_EVT_SUBSCRIBE         = 0,
    MQTT_CLI_EVT_UNSUBSCRIBE       = 1,
    MQTT_CLI_EVT_PUBLISH           = 2,
    MQTT_CLI_EVT_CONN              = 3,
    MQTT_CLI_EVT_DISCONN           = 4,
} mqtt_evt_id_t;


typedef struct {
    uint16_t  evt_id;
    uint16_t  len;
    void     *buffer;
} mqtt_evt_t;


typedef struct {
    const char         *topic_filter;
    uint8_t             qos;
    uint8_t             retained;
    uint8_t             dup;
    uint16_t            id;
    uint16_t            payloadlen;
    void                *payload;
} mqtt_message_t;

typedef void (*mqtt_connected_cb_t)(void);
typedef void (*mqtt_disconnected_cb_t)(void);
typedef void (*mqtt_incoming_pub_cb_t)(char* topic, uint16_t topic_len, char* message, uint16_t message_len);

typedef struct {
    const char *hostname;           /*!< Hostname, to set ipv4 pass it as string) */
    uint32_t    port;               /*!< *MQTT* server port */
   
    int         keepalive;          /*!< *MQTT* keepalive, default is 120 seconds */

    const char *client_id;          /*!< *MQTT* client identifier */
    const char *username;           /*!< *MQTT* username */
    const char *password;           /*!< *MQTT* password */

    int                        is_connected;
    mqtt_connected_cb_t        connected_cb;
    mqtt_disconnected_cb_t     disconnected_cb;
    mqtt_incoming_pub_cb_t     incoming_pub_cb;
} mqtt_client_cfg_t;

int  __mqtt_cli_subscribe(const char* topic_filter, int qos);
int  __mqtt_cli_publish(const char* topic_filter, const char *data, int len, int qos, int retain);
int  __mqtt_cli_unsubscribe(const char* topic_filter);
void __mqtt_cli_conn(void);
void __mqtt_cli_disconn(void);

void creat_mqtt_task(mqtt_client_cfg_t *mqtt_client_cfg);


#endif
