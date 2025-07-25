#include "coapi_pf_ext.h"
#include "coapi_dev_basic.h"
#include "coapi_logger.h"

#include "cos_network_cfg.h"

// 配网模式默认为声波配网
static network_mode_e cfg_net_mode = COAPI_AUDIOWAVE;
//#define FILE_PATH "./test/wave_to_wifi.wav"
static char file_path[256] = {0};

static void cos_read_pcm_file_data(void)
{
    FILE *audiofile = NULL;
    char data[1024];
    int readbyte = 0;

    audiofile = fopen(file_path, "rb");
    if (!audiofile) {
        printf("open file err\n");
    }

    fseek(audiofile, 44, SEEK_SET);

    while (1) {
        memset(data, 0, sizeof(data));
        readbyte = fread(data, 1, sizeof(data), audiofile);
        if (readbyte == -1) {
            xdebug("read file err");
            break;
        } else if ((unsigned long long)readbyte < sizeof(data)) {
            // 传入1k Byte pcm 数据
            coapi_network_data_process(data, sizeof(data), 1);
            break;
        } else {
            coapi_network_data_process(data, sizeof(data), 0);
        }
    }

    if (audiofile != NULL) {
        fclose(audiofile);
    }
    return;
}

#define BLUE_DATA_PACK_LEN_STD (20)

#if 0
//ssid hello password 123456789  uid 11250
static unsigned char netconfig_rec_data[] = {0x43, 0x51, 0x02, 0x01, 0x05,
                                             0x09, 0x04, 0x68, 0x65, 0x6c,
                                             0x6c, 0x6f, 0x31, 0x32, 0x33,
                                             0x34, 0x35, 0x36, 0x37, 0x38,
                                             0x43, 0x51, 0x02, 0x02, 0x05,
                                             0x09, 0x04, 0x39, 0x31, 0x31,
                                             0x32, 0x35, 0x30, 0x2b, 0xf2};

static  unsigned char netconfig_rec_data_lock[] = {0x43, 0x51, 0x00, 0x00, 0x00,
                                                    0x00, 0x00, 0x00, 0x00, 0x00,
                                                    0x00, 0x00, 0x00, 0x00, 0x00,
                                                    0x00, 0x00, 0x00, 0x00, 0x00};


#else
//ssid：hello pw：12345678 uid: 123
#if 0
static unsigned char netconfig_rec_data[] = {0x59, 0x48, 0x02, 0x01, 0x05,
                                             0x08, 0x68, 0x65, 0x6c, 0x6c,
                                             0x6f, 0x31, 0x32, 0x33, 0x34,
                                             0x35, 0x36, 0x37, 0x38, 0x00,
                                             0x59, 0x48, 0x02, 0x02, 0x05,
                                             0x08, 0x00, 0x00, 0x7b};

static  unsigned char netconfig_rec_data_lock[] = {0x59, 0x48, 0x00, 0x00, 0x00,
                                                   0x00, 0x00, 0x00, 0x00, 0x00,
                                                   0x00, 0x00, 0x00, 0x00, 0x00,
                                                   0x00, 0x00, 0x00, 0x00, 0x00};
#else
// ssid:HUAWEI-0405MQ, pw:87654321, uid:7747584
static unsigned char netconfig_rec_data[] = {0x59, 0x48, 0x02, 0x01, 0x0d,
                                             0x08, 0x48, 0x55, 0x41, 0x57,
                                             0x45, 0x49, 0x2d, 0x30, 0x34,
                                             0x30, 0x35, 0x4d, 0x51, 0x38,
                                             0x59, 0x48, 0x02, 0x02, 0x0d,
                                             0x08, 0x37, 0x36, 0x35, 0x34,
                                             0x33, 0x32, 0x31, 0x00, 0x76,
                                             0x38, 0x00};

static  unsigned char netconfig_rec_data_lock[] = {0x59, 0x48, 0x00, 0x00, 0x00,
                                                   0x00, 0x00, 0x00, 0x00, 0x00,
                                                   0x00, 0x00, 0x00, 0x00, 0x00,
                                                   0x00, 0x00, 0x00, 0x00, 0x00};
#endif


#endif




static int pack_len = 0;
static unsigned char* pack_addr = NULL;

static void cos_put_blue_data(void)
{
    int pack_len_curr = 0;

    pack_len = sizeof(netconfig_rec_data)/sizeof(netconfig_rec_data[0]);
    pack_addr = &netconfig_rec_data[0];

    // 模拟收到app的普通数据包
    for(; pack_len > 0; pack_len -= BLUE_DATA_PACK_LEN_STD) {
        pack_len_curr = (pack_len < BLUE_DATA_PACK_LEN_STD)?(pack_len):(BLUE_DATA_PACK_LEN_STD);
        coapi_network_data_process((char*)pack_addr, pack_len_curr, 0);
        pack_addr += BLUE_DATA_PACK_LEN_STD;
    }

    // 模拟收到app的锁定数据包
    coapi_network_data_process((char*)&netconfig_rec_data_lock[0], BLUE_DATA_PACK_LEN_STD, 1);

//_exit_:
    return;
}

/*
 *	通过解析WiFi声波，获得到WiFi的 SSID 、PASSWORD  等信息，
 *	传递到次回调接口里，提供给应用层使用
 **/
static void cos_network_handle_cb(network_info_t *nt_info)
{
    xdebug("ssid: %s passwd: %s", nt_info->ssid, nt_info->passwd);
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
    /*
    将起始地址为 data 长度为 data_len 的数据 发送数据给app端
    */
   xdebug("\r\nwill send to app:");
   for(int index = 0; index < data_len; index++) {
        printf("0x%02x, ", data[index]);
   }
   printf("\r\n");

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
            ret = coapi_network_init(COAPI_AUDIOWAVE, cos_network_handle_cb, NULL);
            if (ret < 0) {
                xerror("coapi network init err!");
                return;
            }
            cos_read_pcm_file_data();
        }
        break;
        case COAPI_BLUECONFIG:
        {
            ret = coapi_network_init(COAPI_BLUECONFIG, cos_network_handle_cb, cos_netconfig_process_cb);
            if (ret < 0) {
                xerror("coapi network init err!");
                return;
            }
            cos_put_blue_data();
        }
        break;
        default:
        break;
    }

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

void cos_network_read_pcm_file_set(char *path)
{
    memset(file_path, 0, sizeof(file_path));
    co_strcpy((char *)file_path, (const char *)path);

    return;
}