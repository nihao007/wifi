#ifndef __SERVER_INTERFACE_H
#define __SERVER_INTERFACE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

struct serverProductInfo {
    bool not_bound; // 未绑定
    bool bound_tips; // 未绑定提示
    bool trial_expired; // 试用过期
};

typedef enum {
    SERVER_CONNECT_OK = 0, // 连接成功 {struct serverProductInfo *product_info}
    SERVER_CONNECT_HTTP_TIMEOUT,
    SERVER_CONNECT_HTTP_RESPONSE_ERROR,
    SERVER_CONNECT_WSS_TIMEOUT,

    // 连接过程，非连接失败
    SERVER_CONNECT_FORCE_OTA = 0x8000,
    SERVER_CONNECT_DEVICE_NOT_REGISTERED,
    SERVER_CONNECT_DEVICE_NOT_BOUND,
    SERVER_CONNECT_HTTP_BOUND_CODE_RETURN,
    SERVER_CONNECT_HTTP_BOUND_CODE_TIMEOUT,
    SERVER_CONNECT_HTTP_BOUND_CODE_EXPIRED,

} serverConnectErr_e;

typedef enum {
    SERVER_DIALOGUE_INFO_STT = 0,
    SERVER_DIALOGUE_INFO_LLM,
    SERVER_DIALOGUE_INFO_TTS_START,
    SERVER_DIALOGUE_INFO_TTS_STOP,
    SERVER_DIALOGUE_INFO_TTS_CONTENT,
} serverDialogueInfo_e;

typedef enum {
    SERVER_DIALOGUE_MODE_MANUAL = 0,
    SERVER_DIALOGUE_MODE_REALTIME,
} serverDialogueMode_e;

extern void serverInit(void);

extern void serverStart(void);
extern void serverStop(void);
extern bool serverIsReady(void);

extern void serverRequestBoundCode(void);
extern void serverReport(void (*reportJsonAddInfo)(cJSON *root));

extern bool serverDialogueIsReady(void);
extern bool serverDialoguePrologueTrigger(void);
extern void serverDialogueSpeakAbort(void);
extern void serverDialogueListenStart(serverDialogueMode_e mode);
extern void serverDialogueListenDataSend(const uint8_t *data, uint16_t size);
extern void serverDialogueListenStop(void);

extern void serverOnDisconnect(void (*cb)(void));
extern void serverOnConnectRusult(void (*cb)(const void *data, serverConnectErr_e err));
extern void serverOnTransmitDone(void (*cb)(bool succ));
extern void serverOnGetDialogueSpeakData(void (*cb)(const uint8_t *data, uint32_t size));
extern void serverOnGetDialogueInfo(void (*cb)(const char *data, serverDialogueInfo_e info));
extern void serverOnGetOtherTxtData(void (*cb)(const char *name, const cJSON *root));

#ifdef __cplusplus
}
#endif

#endif /* __SERVER_INTERFACE_H */
