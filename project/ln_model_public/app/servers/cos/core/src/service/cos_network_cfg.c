#include "coapi_pf_ext.h"
#include "coapi_dev_basic.h"
#include "coapi_logger.h"

#include "cos_network_cfg.h"

// 配网模式默认为BLE配网
static network_mode_e cfg_net_mode = COAPI_BLUECONFIG;

/*
 *	通过解析WiFi声波，获得到WiFi的 SSID 、PASSWORD  等信息，
 *	传递到次回调接口里，提供给应用层使用
 **/
static void cos_network_handle_cb(network_info_t *nt_info)
{
    char tmp_buf[256] = {0};
    xdebug("ssid: %s passwd: %s", nt_info->ssid, nt_info->passwd);

    // fmt-> {"ForceGetSSID":"true","ssid":"tplink","password":"12345678"}
    snprintf(tmp_buf, 255, "{\"ForceGetSSID\":\"true\",\"ssid\":\"%s\",\"password\":\"%s\"}", nt_info->ssid, nt_info->passwd);

    extern void cos_netconfig_info_parser_shell(char *data, uint16_t data_len);
    cos_netconfig_info_parser_shell(tmp_buf, strlen(tmp_buf));

    return;
}

/**
 * @brief 接收到 APP BLE 数据
 * @param data
 * @param size
 * @return 
 */
void cos_put_blue_data(char *data, int size)
{
    coapi_network_data_process_ex(COAPI_BLUECONFIG, data, size, 0);
    return;
}

/**
 * @brief 发送数据给app端
 * @param data
 * @param data_len
 * @return int
 */
static int send_data_to_app(unsigned char* data, int data_len)
{
    if(NULL == data || data_len == 0) {
        return 0;
    }

    extern void cos_ble_trans_svr_notify_send(char *data, uint16_t data_len);
    cos_ble_trans_svr_notify_send((char *)data, data_len);

   return data_len;
}

static int cos_netconfig_process_cb(network_interaction_t *nt_interaction)
{
    return send_data_to_app(nt_interaction->data, nt_interaction->data_len);
}

void cos_network_config_start(network_mode_e mode)
{
    int ret = 0;

    switch (mode)
    {
        case COAPI_AUDIOWAVE:
        {
            xinfo("not support");
            return;
        }
        break;
        case COAPI_BLUECONFIG:
        {
            ret = coapi_network_init(COAPI_BLUECONFIG, cos_network_handle_cb, cos_netconfig_process_cb);
            if (ret < 0) {
                xerror("coapi network init err!");
                return;
            }
        }
        break;
        default:
        break;
    }

    return;
}


void cos_network_config_start_shell(void)
{
    cos_network_config_start(COAPI_BLUECONFIG);
    return;
}

void cos_network_config_stop(network_mode_e mode)
{
    coapi_network_deinit(mode);
    return;
}

network_mode_e cos_network_config_mode_get(void)
{
    return cfg_net_mode;
}

network_mode_e cos_network_config_mode_set(network_mode_e cfg_mode)
{
    cfg_net_mode = cfg_mode;
    return cfg_net_mode;
}