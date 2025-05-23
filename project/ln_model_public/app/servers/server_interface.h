#ifndef __XIAOZHI_SERVER_H__
#define __XIAOZHI_SERVER_H__

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define AUDIO_SAMPLE_RATE       16000
#define AUDIO_FRAME_DURATION    40

#define ABORT_NONE             (NULL)
#define ABORT_REASON           ("wake_word_detected")
#define DETECT_WAKE_WORD       ("你好小智")

typedef enum {
    SERVER_LISTEN_AUTO     = 0, // 自动停止
    SERVER_LISTEN_MANUAL   = 1, // 手动停止
    SERVER_LISTEN_REALTIME = 2, // 持续监听
} server_listen_mode_t;

typedef enum {
    DEV_STATE_UNKNOWN = 0,
    DEV_STATE_STARTING,         //
    DEV_STATE_WIFI_CONFIGURING, //WiFi配网中...
    DEV_STATE_CONNECTING,       //MQTT连接中...
    DEV_STATE_IDLE,             //待命1（MQTT已连接, 未创建会话）
    DEV_STATE_STANDBY,          //待命2...(已创建会话, 既没有聆听，也没有说话)
    DEV_STATE_LISTENING,        //聆听中...
    DEV_STATE_SPEAKING,         //说话中...
    DEV_STATE_UPGRADING,        //升级中...
    DEV_STATE_ACTIVATING,       //激活中...
    DEV_STATE_SLEEPING,         //休眠中...(wifi 保持DTIM3连接, MQTT需要断开？)
    DEV_STATE_FATAL_ERROR,
} device_state_t;

typedef void (*on_server_state_changed_t)(device_state_t);

// Client->Server(MQTT): [STT], [Abort session]
int  server_if_listen_start(server_listen_mode_t mode);
int  server_if_listen_stop(void);
int  server_if_listen_detect(const char *wake_word); //"你好小智"
int  server_if_send_abort(const char *reason);

// Client->Server audio upload
int  server_if_is_audio_channel_opened(void);
int  server_if_is_audio_channel_busy(void);
int server_if_connect(void);
void server_if_audio_upload_start(void);
void server_if_audio_upload_stop(void);
int  server_if_audio_upload_mid(const uint8_t *data, uint16_t len);

// init/connection management
void server_if_task_create(void);
void server_if_register_callback(on_server_state_changed_t cb);


// void OnIncomingAudio(std::function<void(AudioStreamPacket&& packet)> callback);
// void OnIncomingJson(std::function<void(const cJSON* root)> callback);
// void OnAudioChannelOpened(std::function<void()> callback);
// void OnAudioChannelClosed(std::function<void()> callback);
// void OnNetworkError(std::function<void(const std::string& message)> callback);

// virtual bool Start() = 0;
// virtual bool OpenAudioChannel() = 0;
// virtual void CloseAudioChannel() = 0;
// virtual bool IsAudioChannelOpened() const = 0;
// virtual bool IsAudioChannelBusy() const;
// virtual void SendAudio(const AudioStreamPacket& packet) = 0;
// virtual void SendWakeWordDetected(const std::string& wake_word);
// virtual void SendStartListening(ListeningMode mode);
// virtual void SendStopListening();
// virtual void SendAbortSpeaking(AbortReason reason);
// virtual void SendIotDescriptors(const std::string& descriptors);
// virtual void SendIotStates(const std::string& states);

#endif /* __XIAOZHI_SERVER_H__ */
