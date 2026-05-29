#ifndef __USR_APP_H__
#define __USR_APP_H__

#ifdef __cplusplus
extern "C" {
#endif

#define APPLICATION_UPDATE_SLEEP_TIME_DEFAULT 300
#define APPLICATION_UPDATE_SLEEP_TIME_MUSIC 600

typedef enum {
    DEVICE_SLEEP_REASON_FOR_DIALOGUE_IDLE = (0x01 << 0),
    DEVICE_SLEEP_REASON_FOR_TEMP_HIGH = (0x01 << 1),
} deviceSleepReason_e;

typedef enum {
    AUDIO_URL_PLAY_FINISH = 0,
    AUDIO_URL_PLAY_ABOART_BY_KEY,
    AUDIO_URL_PLAY_ABOART_BY_DIALOGUE,
    AUDIO_URL_PLAY_ABOART_BY_SERVER,
    AUDIO_URL_PLAY_ABOART_BY_NEXT_PLAY,
} audioUrlPlayStopReason_e;

extern void applicationRun(void);

extern void applicationSetReboot(const char *reason);
extern void applicationSetPowerOff(const char *reason);

extern void applicationSetSleep(bool en, deviceSleepReason_e reason);
extern uint32_t applicationGetSleep(void);
extern void applicationUpdateEnterSleepTimer(uint32_t second);

extern void applicationSetAudioUrlPlayStopReason(audioUrlPlayStopReason_e reason);

#ifdef __cplusplus
}
#endif

#endif /* __USR_APP_H__ */
