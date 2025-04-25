/**
 * @file   usr_app_core.c
 * @brief  用户应用核心实现，包含与MCU通信的模组端逻辑
 */

#include <string.h>
#include "uart_protocol.h"
#include "osal/osal.h"
#include "utils/debug/log.h"
#include "kernel/FreeRTOS_Adapter/freertos_thread.h"
#include "usr_app_core.h"
#include "servers/server.h"
#include "cJSON.h"
#include "audio_ringbuffer.h"  // 添加音频循环缓冲区头文件
#include "audio_res.h"

/* 定义日志标签 */
#define APP_TAG "APP_CORE"

/* 定义任务优先级和栈大小 */
#define APP_TASK_PRIORITY       OS_PRIORITY_NORMAL
#define APP_TASK_STACK_SIZE     (4*1024)  // 4KB栈大小
#define AUDIO_TASK_PRIORITY     OS_PRIORITY_NORMAL
#define AUDIO_TASK_STACK_SIZE   (4*1024)  // 4KB栈大小

/* 定义通信相关常量 */
#define MCU_RETRY_INTERVAL_MS   300       // MCU重试间隔，300ms
#define MCU_MAX_RETRY_COUNT     3         // MCU最大重试次数
#define MCU_RESPONSE_TIMEOUT_MS 500       // MCU响应超时时间，500ms

/* 模组状态定义 */
typedef enum {
    MODULE_STATE_INIT,              // 初始化状态
    MODULE_STATE_VERSION_QUERY,     // 版本查询状态
    MODULE_STATE_MIC_CONFIG,        // MIC配置状态
    MODULE_STATE_SPK_CONFIG,        // SPK配置状态
    MODULE_STATE_OFFLINE_MIC_CONFIG,    // 离线语音配置状态
    MODULE_STATE_OFFLINE_WKUP_CONFIG,    // 离线语音配置状态
    MODULE_STATE_OFFLINE_VAD_CONFIG,    // 离线语音配置状态
    MODULE_STATE_RUNNING,           // 正常运行状态
    MODULE_STATE_AWAKE_CONFIG,      // 唤醒引脚配置状态
} module_state_t;

/* 应用上下文结构体，减少全局变量 */
typedef struct {
    OS_Thread_t    app_thread;        // 应用线程
    OS_Thread_t    audio_thread;      // 音频发送线程
    uint8_t        app_running;       // 应用运行标志
    uint8_t        play_local;       // 应用运行标志
    uint8_t       *end;
    uint8_t       *curr;
    uint16_t       framesize;
    module_state_t module_state;      // 模组状态
    uint8_t        recv_buffer[UART_RX_PROCESS_BUF_SIZE]; // 接收缓冲区
    uint8_t        player_empty_buffer_num; // 播放器空闲缓冲区数量
} app_context_t;

/* 设备信息 */
static const char *g_device_id = "00:11:22:33:44:56";  // 设备MAC地址
static const char *g_client_id = "2cbe0172-2e41-408e-ae36-39922932f3b5";  // 设备UUID

/* 全局应用上下文 */
static app_context_t g_app_ctx = {0};

static int g_listen, g_olisten, g_vadpressed;
static int o_got_ip;

int g_ap_start, o_ap_start, g_ap_cfg_done, o_ap_cfg_done;

/* 函数前置声明 */
static void app_task_entry(void *arg);
static void audio_task_entry(void *arg);
static int32_t send_version_query(void);
static int32_t send_mic_config(void);
static int32_t send_spk_config(void);
static int32_t send_awake_config(void);
static int32_t send_offline_config(uint8_t cfg_cmd, uint8_t cfg_data);
static int32_t process_mcu_data(SMARTBOT_FRAME *frame, uint8_t *data);
static int32_t send_spk_data(uint8_t *data, uint16_t data_len, uint8_t frame_type);
static int32_t process_config_state(module_state_t state, uint8_t cmd_to_process, uint8_t *p_retry_count);

int user_app_play_local(audio_resource_t res)
{
    if (g_app_ctx.play_local) return -1;

    int playlocal = 1;

    switch (res)
    {
        case AUDIO_RESOURCE_WAKEUP:
        {
            g_app_ctx.curr = audio_res_wakeup.base;
            g_app_ctx.end = audio_res_wakeup.end;
            g_app_ctx.framesize = audio_res_wakeup.framesize;
            break;
        }

        case AUDIO_RESOURCE_BATLOW:
        {
            g_app_ctx.curr = audio_res_batlow.base;
            g_app_ctx.end = audio_res_batlow.end;
            g_app_ctx.framesize = audio_res_batlow.framesize;
            break;
        }

        case AUDIO_RESOURCE_CONNECTED:
        {
            g_app_ctx.curr = audio_res_connected.base;
            g_app_ctx.end = audio_res_connected.end;
            g_app_ctx.framesize = audio_res_connected.framesize;
            break;
        }

        case AUDIO_RESOURCE_NETCFGFAILED:
        {
            g_app_ctx.curr = audio_res_netcfgfailed.base;
            g_app_ctx.end = audio_res_netcfgfailed.end;
            g_app_ctx.framesize = audio_res_netcfgfailed.framesize;
            break;
        }

        case AUDIO_RESOURCE_NETCFG:
        {
            g_app_ctx.curr = audio_res_netcfg.base;
            g_app_ctx.end = audio_res_netcfg.end;
            g_app_ctx.framesize = audio_res_netcfg.framesize;
            break;
        }

        case AUDIO_RESOURCE_NETCFGDONE:
        {
            g_app_ctx.curr = audio_res_netcfgdone.base;
            g_app_ctx.end = audio_res_netcfgdone.end;
            g_app_ctx.framesize = audio_res_netcfgdone.framesize;
            break;
        }

        default:
        {
            playlocal = 0;
            break;
        }
    }

    g_app_ctx.play_local = playlocal;

    LOG(LOG_LVL_INFO, "g_app_ctx.play_local: %d %d\r\n", res, g_app_ctx.play_local);

    return 0;
}

/* 消息处理回调函数 */
static int xiaozhi_server_message_handler(server_message_t *msg, const uint8_t *audio_data, size_t audio_len)
{
    if (!msg) {
        return 0;
    }

    switch (msg->type) {
        case SERVER_MSG_HELLO:
            LOG(LOG_LVL_INFO, "[XZ] Received hello message\r\n");
            break;

        case SERVER_MSG_LISTEN:
            LOG(LOG_LVL_INFO, "[XZ] Received listen message: state=%s, mode=%s\r\n",
                msg->data.listen.state, msg->data.listen.mode);
            break;

        case SERVER_MSG_TTS:
            if (msg->data.tts.state == SERVER_TTS_SENTENCE_START) {
                LOG(LOG_LVL_INFO, "[XZ] TTS text: %s\r\n", msg->data.tts.text);
            }

            if (msg->data.tts.state == SERVER_TTS_START) {
                LOG(LOG_LVL_INFO, "[XZ] TTS start\r\n");
                uint8_t cmd_data[2] = {RECV_SPK_DATA_CMD, 0};
                smartbot_uart_send(CMD_WORD, 2, cmd_data);
                // send_offline_config(0x06, 0x01);
            } else if (msg->data.tts.state == SERVER_TTS_STOP) {
                LOG(LOG_LVL_INFO, "[XZ] TTS stop\r\n");
                uint8_t cmd_data[2] = {RECV_SPK_DATA_CMD, 2};
                smartbot_uart_send(CMD_WORD, 2, cmd_data);
            }

            break;
        case SERVER_MSG_STT:
            LOG(LOG_LVL_INFO, "[XZ] STT text=%s\r\n",
                msg->data.stt.text);
            break;
        case SERVER_MSG_LLM:
            LOG(LOG_LVL_INFO, "[XZ] LLM emotion=%s\r\n",
                msg->data.llm.emotion);
            break;

        case SERVER_MSG_AUDIO:
            // 循环等待直到可以发送音频数据
            // while (audio_ringbuffer_should_stop_receiving()) {
            //     OS_MsDelay(50); // 等待50ms后重试

            //     // 如果应用已停止运行,退出循环
            //     if (!g_app_ctx.app_running) {
            //         LOG(LOG_LVL_WARN, "[XZ] App stopped while waiting to send audio\r\n");
            //         return 0;
            //     }
            // }

            // LOG(LOG_LVL_INFO, "[XZ] audio downstream %d\r\n", audio_len);

            // 将音频数据添加到循环缓冲区
            audio_ringbuffer_put(audio_data, audio_len, 1);

            break;
        case SERVER_MSG_DISCONNECTED:
            LOG(LOG_LVL_INFO, "[XZ] Received disconnected message\r\n");
            break;
        default:
            LOG(LOG_LVL_INFO, "[XZ] Received unknown message type: %d\r\n", msg->type);
            break;
    }

    return 0;
}

/**
 * @brief 初始化用户应用
 *
 * @param port     串口端口号
 * @param baudrate 波特率
 * @return int32_t 0表示成功，非0表示失败
 */
int32_t usr_app_init(uint8_t port, uint32_t baudrate)
{
    int32_t ret;

    /* 检查是否已初始化 */
    if (g_app_ctx.app_running) {
        LOG(LOG_LVL_WARN, "[%s] App already initialized\r\n", APP_TAG);
        return 0;
    }

    /* 初始化音频循环缓冲区 */
    if (audio_ringbuffer_init() != 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to initialize audio ringbuffer\r\n", APP_TAG);
        return -1;
    }

    /* 初始化Xiaozhi服务器 */
    if (server_init(g_device_id, g_client_id, xiaozhi_server_message_handler) != 0) {
        LOG(LOG_LVL_ERROR, "[XZ] Failed to initialize Xiaozhi server\r\n");
        return -1;
    }

    /* 初始化串口 */
    LOG(LOG_LVL_INFO, "[%s] Initializing UART, port: %d, baudrate: %ld\r\n", APP_TAG, port, baudrate);

    ret = smartbot_uart_init(port, baudrate);
    if (ret != 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to initialize UART\r\n", APP_TAG);
        return -1;
    }

    /* 设置运行标志和初始状态 */
    g_app_ctx.app_running = 1;
    g_app_ctx.module_state = MODULE_STATE_INIT;
    g_app_ctx.player_empty_buffer_num = 0;

    /* 创建音频发送线程 */
    if (OS_ThreadCreate(&g_app_ctx.audio_thread, "Audio_Task", audio_task_entry,
                        NULL, AUDIO_TASK_PRIORITY, AUDIO_TASK_STACK_SIZE) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create Audio task\r\n", APP_TAG);
        g_app_ctx.app_running = 0;
        return -1;
    }

    /* 创建应用线程 */
    if (OS_ThreadCreate(&g_app_ctx.app_thread, "APP_Task", app_task_entry,
                        NULL, APP_TASK_PRIORITY, APP_TASK_STACK_SIZE) != OS_OK) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to create APP task\r\n", APP_TAG);
        g_app_ctx.app_running = 0;
        return -1;
    }

    LOG(LOG_LVL_INFO, "[%s] App initialized successfully\r\n", APP_TAG);

    return 0;
}

static void usr_listen(int start)
{
    if (start)
    {
        // send_offline_config(0x04, 0x01);
    }
    else
    {
        // send_offline_config(0x04, 0x00);
        send_offline_config(0x01, 0x00);
    }
}

void usr_app_vad_pressed(void)
{
    g_vadpressed = 1;
}

/**
 * @brief 处理配置状态的命令发送与响应
 * 
 * @param state 当前状态
 * @param cmd_to_process 要处理的命令类型
 * @param p_retry_count 重试计数器指针
 * @return int32_t 状态处理结果，0成功，负数表示失败
 */
static int32_t process_config_state(module_state_t state, uint8_t cmd_to_process, uint8_t *p_retry_count)
{
    int32_t ret;
    SMARTBOT_FRAME frame;
    uint8_t response[2] = {0};
    
    // 根据状态确定要发送的命令
    switch (state) {
        case MODULE_STATE_VERSION_QUERY:
            ret = send_version_query();
            break;
        case MODULE_STATE_MIC_CONFIG:
            ret = send_mic_config();
            break;
        case MODULE_STATE_SPK_CONFIG:
            ret = send_spk_config();
            break;
        case MODULE_STATE_AWAKE_CONFIG:
            ret = send_awake_config();
            break;
        case MODULE_STATE_OFFLINE_MIC_CONFIG:
            ret = send_offline_config(0x01, 0x00);
            break;
        case MODULE_STATE_OFFLINE_WKUP_CONFIG:
            ret = send_offline_config(0x03, 0x01);
            break;
        case MODULE_STATE_OFFLINE_VAD_CONFIG:
            ret = send_offline_config(0x04, 160);
            break;
        default:
            LOG(LOG_LVL_ERROR, "[%s] Invalid state for config processing: %d\r\n", APP_TAG, state);
            return -1;
    }
    
    // 发送命令失败处理
    if (ret != 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send command for state %d\r\n", APP_TAG, state);
        OS_MsDelay(MCU_RETRY_INTERVAL_MS);
        return -1;
    }
    
    // 等待响应
    memset(&frame, 0, sizeof(SMARTBOT_FRAME));
    memset(g_app_ctx.recv_buffer, 0, sizeof(g_app_ctx.recv_buffer));
    ret = smartbot_uart_recv(&frame, MCU_RESPONSE_TIMEOUT_MS, g_app_ctx.recv_buffer);

    smartbot_frame_head_printf(&frame);
    smartbot_frame_data_printf(frame.data, frame.data_len);
    
    // 处理响应
    if (ret > 0 && (frame.cmd == CMD_WORD || frame.cmd == 0x07) && frame.data_len > 0 && frame.data[0] == cmd_to_process) {
        LOG(LOG_LVL_INFO, "[%s] Received response for command 0x%02X\r\n", APP_TAG, cmd_to_process);
        
        // 对于需要检查成功状态的命令
        if (state == MODULE_STATE_OFFLINE_MIC_CONFIG ||
            state == MODULE_STATE_OFFLINE_WKUP_CONFIG ||
            state == MODULE_STATE_OFFLINE_VAD_CONFIG)
        {
            LOG(LOG_LVL_INFO, "frame.data_len : %d frame.data[2] : %d\r\n", frame.data_len, frame.data[2]);
            if (frame.data_len > 1 && frame.data[2] == 0) {
                // 配置成功，进入下一状态
                LOG(LOG_LVL_INFO, "[%s] Command 0x%02X config successful\r\n", APP_TAG, cmd_to_process);
                g_app_ctx.module_state++;
                *p_retry_count = 0;
                // 如果已完成所有配置，打印进入运行状态消息
                if (g_app_ctx.module_state == MODULE_STATE_RUNNING) {
                    LOG(LOG_LVL_INFO, "[%s] Module initialization complete, entering normal operation\r\n", APP_TAG);
                }
                return 0;
            } else {
                goto __CONFIG_FAILED;
            }
        }
        else if (state >= MODULE_STATE_MIC_CONFIG) {
            if (frame.data_len > 1 && frame.data[1] == 0) {
                // 配置成功，进入下一状态
                LOG(LOG_LVL_INFO, "[%s] Command 0x%02X config successful\r\n", APP_TAG, cmd_to_process);
                g_app_ctx.module_state++;
                *p_retry_count = 0;
                // 如果已完成所有配置，打印进入运行状态消息
                if (g_app_ctx.module_state == MODULE_STATE_RUNNING) {
                    LOG(LOG_LVL_INFO, "[%s] Module initialization complete, entering normal operation\r\n", APP_TAG);
                }
                return 0;
            } else {
__CONFIG_FAILED:
                // 配置失败，重试或重置
                LOG(LOG_LVL_ERROR, "[%s] Command 0x%02X config failed\r\n", APP_TAG, cmd_to_process);
                if (++(*p_retry_count) >= MCU_MAX_RETRY_COUNT) {
                    g_app_ctx.module_state = MODULE_STATE_INIT;
                    *p_retry_count = 0;
                }
                OS_MsDelay(MCU_RETRY_INTERVAL_MS);
                return -2;
            }
        } else {
            // 版本查询
            response[0] = GET_MCU_VERSION_CMD;
            response[1] = 1;
            smartbot_uart_send(GET_MCU_VERSION_CMD, sizeof(response), response);
            g_app_ctx.module_state = MODULE_STATE_MIC_CONFIG;
            *p_retry_count = 0;
            return 0;
        }
    } else {
        // 超时或无效响应
        if (++(*p_retry_count) >= MCU_MAX_RETRY_COUNT) {
            LOG(LOG_LVL_ERROR, "[%s] Failed after %d retries for state %d\r\n", 
                APP_TAG, *p_retry_count, state);
            g_app_ctx.module_state = MODULE_STATE_INIT;
            *p_retry_count = 0;
        }
        OS_MsDelay(MCU_RETRY_INTERVAL_MS);
        return -3;
    }
}

/**
 * @brief 应用任务入口函数
 *
 * 处理与MCU的通信流程
 *
 * @param arg 任务参数
 */
static void app_task_entry(void *arg)
{
    (void *)(arg);
    SMARTBOT_FRAME frame;
    int32_t ret;
    uint8_t retry_count = 0;
    uint8_t response[2] = {0};
    uint8_t cmd_to_process = 0;
    module_state_t old_state = MODULE_STATE_INIT;
    
    LOG(LOG_LVL_INFO, "[%s] App task started\r\n", APP_TAG);
    LOG(LOG_LVL_INFO, "[%s] Waiting for MCU to send version...\r\n", APP_TAG);

    while (g_app_ctx.app_running) {
        // 清空接收缓冲区
        memset(&frame, 0, sizeof(SMARTBOT_FRAME));
        memset(g_app_ctx.recv_buffer, 0, sizeof(g_app_ctx.recv_buffer));

        // 状态机处理逻辑
        switch (g_app_ctx.module_state) {
            case MODULE_STATE_INIT:
                // 等待MCU发送版本号或直接进入下一阶段
                ret = smartbot_uart_recv(&frame, MCU_RESPONSE_TIMEOUT_MS, g_app_ctx.recv_buffer);
                if (ret > 0 && frame.cmd == CMD_WORD && frame.data_len > 0 && 
                    frame.data[0] == GET_MCU_VERSION_CMD) {
                    // 收到版本号，发送成功响应
                    response[0] = GET_MCU_VERSION_CMD;
                    response[1] = 1;
                    smartbot_uart_send(GET_MCU_VERSION_CMD, sizeof(response), response);
                    LOG(LOG_LVL_INFO, "[%s] Received MCU version report\r\n", APP_TAG);
                }
                // 无论是否接收到，都进入版本查询状态
                g_app_ctx.module_state = MODULE_STATE_VERSION_QUERY;
                retry_count = 0;
                break;

            case MODULE_STATE_VERSION_QUERY:
                cmd_to_process = GET_MCU_VERSION_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;
                
            case MODULE_STATE_MIC_CONFIG:
                cmd_to_process = SET_MIC_PARAM_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;
                
            case MODULE_STATE_SPK_CONFIG:
                cmd_to_process = SET_SPK_PARAM_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;
                
            case MODULE_STATE_AWAKE_CONFIG:
                cmd_to_process = SET_AWAKE_GPIO_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;

            case MODULE_STATE_OFFLINE_MIC_CONFIG:
                cmd_to_process = SET_OFFLINE_VOICE_CONFIG_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;
            case MODULE_STATE_OFFLINE_WKUP_CONFIG:
                cmd_to_process = SET_OFFLINE_VOICE_CONFIG_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;
            case MODULE_STATE_OFFLINE_VAD_CONFIG:
                cmd_to_process = SET_OFFLINE_VOICE_CONFIG_CMD;
                process_config_state(g_app_ctx.module_state, cmd_to_process, &retry_count);
                break;

            case MODULE_STATE_RUNNING:
                // 正常运行状态，接收MCU数据并处理
                ret = smartbot_uart_recv(&frame, 10, g_app_ctx.recv_buffer); // 短超时，避免阻塞太久
                if (ret > 0) {
                    process_mcu_data(&frame, g_app_ctx.recv_buffer);
                }

                if (g_vadpressed)
                {
                    g_vadpressed = 0;
                    
                    uint8_t cmd_data[3];

                    cmd_data[0] = SET_OFFLINE_VOICE_CONFIG_CMD;
                    cmd_data[1] = 0x05;
                    cmd_data[2] = 0x01;

                    LOG(LOG_LVL_INFO, "[%s] Sending vad wakeup command\r\n", APP_TAG);

                    smartbot_uart_send(CMD_WORD, sizeof(cmd_data), cmd_data);

                    g_listen = 1;
                }

                if (!g_olisten && g_listen)
                {
                    g_olisten = g_listen;
                    // usr_listen(1);
                    server_send_abort("wake_word_detected");
                    user_app_play_local(AUDIO_RESOURCE_WAKEUP);
                }
                else if (g_olisten && !g_listen)
                {
                    g_olisten = g_listen;
                    // usr_listen(0);
                }

                extern int g_got_ip;
                if (!o_got_ip && g_got_ip)
                {
                    o_got_ip = g_got_ip;
                    user_app_play_local(AUDIO_RESOURCE_CONNECTED);
                }

                if (!o_ap_start && g_ap_start)
                {
                    LOG(LOG_LVL_INFO, "[XZ] net config start\r\n");
                    o_ap_start = g_ap_start;
                    user_app_play_local(AUDIO_RESOURCE_NETCFG);
                }

                if (!o_ap_cfg_done && g_ap_cfg_done)
                {
                    LOG(LOG_LVL_INFO, "[XZ] net config done\r\n");
                    o_ap_cfg_done = g_ap_cfg_done;
                    user_app_play_local(AUDIO_RESOURCE_NETCFGDONE);
                }
                break;

            default:
                // 未知状态，重置
                g_app_ctx.module_state = MODULE_STATE_INIT;
                break;
        }

        // 短暂延时，避免CPU占用过高
        OS_MsDelay(10);
    }

    LOG(LOG_LVL_INFO, "[%s] App task exited\r\n", APP_TAG);
}

/**
 * @brief 发送版本查询命令
 *
 * @return int32_t 0表示成功，非0表示失败
 */
static int32_t send_version_query(void)
{
    uint8_t cmd_data = GET_MCU_VERSION_CMD;
    int32_t ret;

    LOG(LOG_LVL_INFO, "[%s] Sending version query command\r\n", APP_TAG);

    ret = smartbot_uart_send(CMD_WORD, 1, &cmd_data);
    if (ret < 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send version query command\r\n", APP_TAG);
        return -1;
    }

    return 0;
}

static inline uint32_t le2be_u32(uint32_t le)
{
    return ((le & 0xFF) << 24) | ((le & 0xFF00) << 8) | ((le >> 16) & 0xFF) | ((le >> 24));
}

/**
 * @brief 发送MIC配置命令
 *
 * @return int32_t 0表示成功，非0表示失败
 */
static int32_t send_mic_config(void)
{
    MIC_CONFIG mic_config;
    uint8_t cmd_data[sizeof(MIC_CONFIG) + 1]; // +1 for sub-command
    int32_t ret;

    /* 设置MIC配置参数 */
    mic_config.sample_rate = le2be_u32(16000);  // 16kHz
    mic_config.bit = 16;             // 16位
    mic_config.channels = 1;         // 单声道
    mic_config.mic_gain = 80;        // 增益80%
    mic_config.format = 0;           // PCM格式
    mic_config.max_recv_len = le2be_u32(1024);  // 最大接收长度

    /* 构建命令数据 */
    cmd_data[0] = SET_MIC_PARAM_CMD;
    memcpy(&cmd_data[1], &mic_config, sizeof(MIC_CONFIG));

    LOG(LOG_LVL_INFO, "[%s] Sending MIC config command\r\n", APP_TAG);

    ret = smartbot_uart_send(CMD_WORD, sizeof(cmd_data), cmd_data);
    if (ret < 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send MIC config command\r\n", APP_TAG);
        return -1;
    }

    return 0;
}

/**
 * @brief 发送SPK配置命令
 *
 * @return int32_t 0表示成功，非0表示失败
 */
static int32_t send_spk_config(void)
{
    SPK_CONFIG spk_config;
    uint8_t cmd_data[sizeof(SPK_CONFIG) + 1]; // +1 for sub-command
    int32_t ret;

    /* 设置SPK配置参数 */
    spk_config.sample_rate = le2be_u32(16000);  // 16kHz
    spk_config.bit = 16;             // 16位
    spk_config.spk_volume = 70;      // 音量70%
    spk_config.format = 2;           // PCM格式
    spk_config.max_send_len = le2be_u32(520);  // 最大发送长度

    /* 构建命令数据 */
    cmd_data[0] = SET_SPK_PARAM_CMD;
    memcpy(&cmd_data[1], &spk_config, sizeof(SPK_CONFIG));

    LOG(LOG_LVL_INFO, "[%s] Sending SPK config command\r\n", APP_TAG);

    ret = smartbot_uart_send(CMD_WORD, sizeof(cmd_data), cmd_data);
    if (ret < 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send SPK config command\r\n", APP_TAG);
        return -1;
    }

    return 0;
}

/**
 * @brief 发送唤醒引脚配置命令
 *
 * @return int32_t 0表示成功，非0表示失败
 */
static int32_t send_awake_config(void)
{
    uint8_t cmd_data[2]; // 子命令 + 配置值
    int32_t ret;

    /* 设置唤醒引脚配置 */
    cmd_data[0] = SET_AWAKE_GPIO_CMD;
    cmd_data[1] = 1;  // 1表示启用唤醒引脚

    LOG(LOG_LVL_INFO, "[%s] Sending awake GPIO config command\r\n", APP_TAG);

    ret = smartbot_uart_send(CMD_WORD, sizeof(cmd_data), cmd_data);
    if (ret < 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send awake GPIO config command\r\n", APP_TAG);
        return -1;
    }

    return 0;
}

static int32_t send_offline_config(uint8_t cfg_cmd, uint8_t cfg_data)
{
    uint8_t cmd_data[3];
    int32_t ret;

    cmd_data[0] = SET_OFFLINE_VOICE_CONFIG_CMD;
    cmd_data[1] = cfg_cmd;
    cmd_data[2] = cfg_data;

    if (cfg_cmd == 0x01) LOG(LOG_LVL_INFO, "[%s] ============= MIC %02X\r\n", APP_TAG, cfg_data);
    if (cfg_cmd == 0x04) LOG(LOG_LVL_INFO, "[%s] ============= VAD %02X\r\n", APP_TAG, cfg_data);
    if (cfg_cmd == 0x06) LOG(LOG_LVL_INFO, "[%s] ============= TIO %02X\r\n", APP_TAG, cfg_data);

    // LOG(LOG_LVL_INFO, "[%s] Sending offline config %02X %02X\r\n", APP_TAG, cfg_cmd, cfg_data);

    ret = smartbot_uart_send(CMD_WORD, sizeof(cmd_data), cmd_data);
    if (ret < 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send offline config command\r\n", APP_TAG);
        return -1;
    }

    return 0;
}

/**
 * @brief 处理MCU发送的数据
 *
 * @param frame 接收到的帧
 * @param data  接收到的数据
 * @return int32_t 0表示成功，非0表示失败
 */
static int32_t process_mcu_data(SMARTBOT_FRAME *frame, uint8_t *data)
{
    int32_t ret = 0;
    uint8_t response[2];

    if (frame == NULL || data == NULL) {
        return -1;
    }

    /* 根据命令类型处理数据 */
    if (frame->cmd == CMD_WORD && frame->data_len > 0) {
        uint8_t sub_cmd = data[0];

        switch (sub_cmd) {
            case GET_MCU_VERSION_CMD:
                /* MCU版本信息 */
                LOG(LOG_LVL_INFO, "[%s] Received MCU version info\r\n", APP_TAG);
                /* 打印版本信息 */
                smartbot_frame_data_printf(data, frame->data_len);
                /* 发送响应 */
                response[0] = GET_MCU_VERSION_CMD;
                response[1] = 1; // 1表示成功
                ret = smartbot_uart_send(GET_MCU_VERSION_CMD, sizeof(response), response);
                g_app_ctx.module_state = MODULE_STATE_VERSION_QUERY;
                break;

            case SET_SPK_PARAM_CMD:
                break;

            case SEND_MIC_DATA_CMD:
            {
                
                /* 接收MIC数据 */
                // g_app_ctx.player_empty_buffer_num = data[1]; // 更新 8006 芯片播放器的buffer空闲数量

                int vad_status = data[1];

                // LOG(LOG_LVL_INFO, "[%s] SEND_MIC_DATA_CMD vad_status %d\r\n", APP_TAG, vad_status);

                switch (vad_status)
                {
                    case 0:
                        // LOG(LOG_LVL_INFO, "[%s] start listen\r\n", APP_TAG);
                        server_start_listen(SERVER_LISTEN_AUTO);
                        break;

                    case 1:
                        // LOG(LOG_LVL_INFO, "[%s] Send mic data: %d\r\n", APP_TAG, frame->data_len - 2);
                        ret = server_send_audio(&data[2], frame->data_len - 2);
                        if (ret < 0) {
                            LOG(LOG_LVL_ERROR, "[%s] Failed to send audio data to Xiaozhi server\r\n", APP_TAG);
                        }
                        break;

                    case 2:
                        g_listen = 0;
                        // LOG(LOG_LVL_INFO, "[%s] stop listen\r\n", APP_TAG);
                        send_offline_config(0x06, 0x01);
                        server_stop_listen();
                        break;

                    default:
                        break;
                }

                break;
            }

            case RECV_SPK_DATA_CMD:
                /* 处理SPK数据响应 */
                // LOG(LOG_LVL_INFO, "[%s] Received SPK data response\r\n", APP_TAG);
                break;

            case OFFLINE_WAKEUP_CMD:
            {
                LOG(LOG_LVL_INFO, "[%s] Received OFFLINE_WAKEUP_CMD\r\n", APP_TAG);
                g_listen = 1;
                break;
            }

            default:
                LOG(LOG_LVL_WARN, "[%s] Unknown sub command: 0x%02X\r\n", APP_TAG, sub_cmd);
                break;
        }
    }

    return ret;
}

/**
 * @brief 音频处理线程入口函数
 *
 * 从循环缓冲区读取音频数据并发送到MCU
 *
 * @param arg 线程参数
 */
static void audio_task_entry(void *arg)
{
    (void *)(arg);

    static audio_frame_t frame;
    int ret;

    LOG(LOG_LVL_INFO, "[%s] Audio task started\r\n", APP_TAG);

    while (g_app_ctx.app_running)
    {
        if (!g_app_ctx.play_local)
        {
            /* 等待信号量，表示有新的音频数据 */
            if (audio_ringbuffer_wait(100) == 0) {
                /* 从循环缓冲区获取一帧音频数据 */
                if (audio_ringbuffer_get(&frame) == 0) {
                    /* 发送数据到MCU */
                    do {
                        // if ((g_app_ctx.player_empty_buffer_num != 0)) {
                            ret = send_spk_data(frame.data, frame.size, frame.type);
                            OS_MsDelay(20);
                        // }
                        if (ret != 0) OS_MsDelay(10);
                    } while (ret != 0 && g_app_ctx.app_running); // 如果发送失败且应用仍在运行则继续重试
                }

                // g_app_ctx.player_empty_buffer_num--;
            }
            /* 短暂延时，避免CPU占用过高 */
            OS_MsDelay(1);
        }
        else
        {
            uint8_t cmd_data[2] = {RECV_SPK_DATA_CMD, 0};
            smartbot_uart_send(CMD_WORD, 2, cmd_data);
            while (g_app_ctx.curr + g_app_ctx.framesize <= g_app_ctx.end)
            {
                do
                {
                    ret = send_spk_data(g_app_ctx.curr, g_app_ctx.framesize, 1);
                    OS_MsDelay(30);
                    if (ret != 0) OS_MsDelay(10);
                }
                while (ret != 0); // 如果发送失败且应用仍在运行则继续重试
                g_app_ctx.curr += g_app_ctx.framesize;
            }
            OS_MsDelay(20);
            g_app_ctx.play_local = 0;
            cmd_data[1] = 2;
            smartbot_uart_send(CMD_WORD, 2, cmd_data);
        }
    }

    LOG(LOG_LVL_INFO, "[%s] Audio task exited\r\n", APP_TAG);
    OS_ThreadDelete(NULL);
}

/**
 * @brief 发送喇叭播放数据函数
 *
 * 实际发送数据到MCU并等待响应
 *
 * @param data     音频数据
 * @param data_len 数据长度
 * @param frame_type 帧类型 (0:首帧, 1:中间帧, 2:尾帧)
 * @return int32_t 0表示成功，非0表示失败
 */
static int32_t send_spk_data(uint8_t *data, uint16_t data_len, uint8_t frame_type)
{
    uint8_t *cmd_data = NULL;
    static uint32_t pktnum = 0;
    int ret;

    if (data == NULL || data_len == 0) {
        return -1;
    }

    /* 分配命令数据缓冲区 */
    cmd_data = OS_Malloc(data_len + 6); // +2 for sub-command and frame type
    if (cmd_data == NULL) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to allocate memory for SPK data\r\n", APP_TAG);
        return -1;
    }

    /* 构建命令数据 */
    cmd_data[0] = RECV_SPK_DATA_CMD;  // 子命令
    cmd_data[1] = frame_type;         // 帧类型
    *((uint32_t *)&(cmd_data[2])) = le2be_u32(pktnum);
    memcpy(&cmd_data[6], data, data_len);

    // 发送数据
    ret = smartbot_uart_send(CMD_WORD, data_len + 6, cmd_data);
    OS_Free(cmd_data);

    if (ret < 0) {
        LOG(LOG_LVL_ERROR, "[%s] Failed to send SPK data, ret: %d\r\n", APP_TAG, ret);
        return -1;
    }

    pktnum++;

    return 0;
}

/**
 * @brief 停止用户应用
 *
 * @return int32_t 0表示成功，非0表示失败
 */
int32_t usr_app_stop(void)
{
    /* 检查应用是否运行 */
    if (!g_app_ctx.app_running) {
        LOG(LOG_LVL_WARN, "[%s] App not running\r\n", APP_TAG);
        return 0;
    }

    /* 清除运行标志 */
    g_app_ctx.app_running = 0;

    /* 断开Xiaozhi服务器连接 */
    server_disconnect();

    /* 等待线程退出 */
    LOG(LOG_LVL_INFO, "[%s] Waiting for threads to exit\r\n", APP_TAG);
    OS_MsDelay(1000);

    /* 清理循环缓冲区资源 */
    audio_ringbuffer_deinit();
    LOG(LOG_LVL_INFO, "[%s] Audio ringbuffer cleaned up\r\n", APP_TAG);

    LOG(LOG_LVL_INFO, "[%s] App stopped\r\n", APP_TAG);

    return 0;
}
