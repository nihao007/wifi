#ifndef __SERVER_H
#define __SERVER_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum server_listen_indicator
{
    SERVER_LISTEN_START = 0,
    SERVER_LISTEN_MID   = 1,
    SERVER_LISTEN_STOP  = 2,
}
server_listen_indi_t;

int server_upload_audio(server_listen_indi_t indicator, uint8_t *data, uint16_t size);
int server_connect_network(void);

int server_network_connected_callback(void);

#ifdef __cplusplus
}
#endif

#endif /* __SERVER_H */