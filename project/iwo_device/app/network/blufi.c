
#include "osal/osal.h"

#include "gapm_task.h"
#include "gattc_task.h"
#include "ln_ble_advertising.h"
#include "ln_ble_app_kv.h"
#include "ln_ble_connection_manager.h"
#include "ln_ble_event_manager.h"
#include "ln_ble_gap.h"
#include "ln_ble_gatt.h"
#include "ln_ble_rw_app_task.h"
#include "ln_ble_scan.h"
#include "ln_ble_smp.h"
#include "ln_ble_trans_server.h"
#include "ln_utils.h"
#include "ln_wifi_err.h"
#include "utils/system_parameter.h"
#include "wifi.h"
#include "wifi_manager.h"
#include "wifi_port.h"

#include "blufi.h"
#include "board.h"
#include "network_manager.h"

#define LOG_TAG "[blufi]"
#define LOG_LEVEL LOG_LEVEL_DEBUG
#include <utils/debug/ulog/ulog.h>

#define SERVICE_INDEX_BLUFI 1

#define CHAR_VAL_MAX_LEN 1024

#define DEF_BLE_MTU_SIZE 256

#define BLUFI_VER_MAJOR 0x01
#define BLUFI_VER_MINOR 0x00
#define BLUFI_VERSION ((BLUFI_VER_MAJOR << 8) | BLUFI_VER_MINOR) // Version + Subversion

/* BLUFI HEADER + TOTAL(REMAIN) LENGTH + CRC + L2CAP RESERVED */
#define BLUFI_MTU_RESERVED_SIZE (sizeof(blufi_hdr_t) + 2 + 2 + 3)
#define BLUFI_FRAG_DATA_DEFAULT_LEN (DEF_BLE_MTU_SIZE - BLUFI_MTU_RESERVED_SIZE)

#define BLUFI_DATA_SEC_MODE_CHECK_MASK 0x01
#define BLUFI_DATA_SEC_MODE_ENC_MASK 0x02
#define BLUFI_CTRL_SEC_MODE_CHECK_MASK 0x10

#define BLUFI_TYPE_SHIFT 0
#define BLUFI_TYPE_MASK 0x03
#define BLUFI_SUBTYPE_SHIFT 2
#define BLUFI_SUBTYPE_MASK 0xFC

#define BLUFI_GET_TYPE(type) ((type) & BLUFI_TYPE_MASK)
#define BLUFI_GET_SUBTYPE(type) (((type) & BLUFI_SUBTYPE_MASK) >> BLUFI_SUBTYPE_SHIFT)

#define BLUFI_TYPE_CTRL 0x0
#define BLUFI_TYPE_CTRL_SUBTYPE_ACK 0x00
#define BLUFI_TYPE_CTRL_SUBTYPE_SET_SEC_MODE 0x01
#define BLUFI_TYPE_CTRL_SUBTYPE_SET_WIFI_OPMODE 0x02
#define BLUFI_TYPE_CTRL_SUBTYPE_CONN_TO_AP 0x03
#define BLUFI_TYPE_CTRL_SUBTYPE_DISCONN_FROM_AP 0x04
#define BLUFI_TYPE_CTRL_SUBTYPE_GET_WIFI_STATUS 0x05
#define BLUFI_TYPE_CTRL_SUBTYPE_GET_VERSION 0x07
#define BLUFI_TYPE_CTRL_SUBTYPE_DISCONNECT_BLE 0x08
#define BLUFI_TYPE_CTRL_SUBTYPE_GET_WIFI_LIST 0x09

#define BLUFI_TYPE_DATA 0x1
#define BLUFI_TYPE_DATA_SUBTYPE_NEG 0x00
#define BLUFI_TYPE_DATA_SUBTYPE_STA_BSSID 0x01
#define BLUFI_TYPE_DATA_SUBTYPE_STA_SSID 0x02
#define BLUFI_TYPE_DATA_SUBTYPE_STA_PASSWD 0x03
#define BLUFI_TYPE_DATA_SUBTYPE_WIFI_REP 0x0f
#define BLUFI_TYPE_DATA_SUBTYPE_REPLY_VERSION 0x10
#define BLUFI_TYPE_DATA_SUBTYPE_WIFI_LIST 0x11
#define BLUFI_TYPE_DATA_SUBTYPE_ERROR_INFO 0x12
#define BLUFI_TYPE_DATA_SUBTYPE_CUSTOM_DATA 0x13

#define BLUFI_BUILD_TYPE(type, subtype) (((type) & BLUFI_TYPE_MASK) | ((subtype) << BLUFI_SUBTYPE_SHIFT))

#define BLUFI_FC_ENC_MASK 0x01
#define BLUFI_FC_CHECK_MASK 0x02
#define BLUFI_FC_REQ_ACK_MASK 0x08
#define BLUFI_FC_FRAG_MASK 0x10

#define BLUFI_FC_ENC 0x01
#define BLUFI_FC_CHECK 0x02

#define BLUFI_FC_DIR_E2P 0x04

#define BLUFI_FC_FRAG 0x10

#define BLUFI_FC_IS_ENC(fc) ((fc) & BLUFI_FC_ENC_MASK)
#define BLUFI_FC_IS_CHECK(fc) ((fc) & BLUFI_FC_CHECK_MASK)

#define BLUFI_FC_IS_REQ_ACK(fc) ((fc) & BLUFI_FC_REQ_ACK_MASK)

#define BLUFI_TYPE_IS_DATA(type) (BLUFI_GET_TYPE((type)) == BLUFI_TYPE_DATA)
#define BLUFI_TYPE_IS_CTRL(type) (BLUFI_GET_TYPE((type)) == BLUFI_TYPE_CTRL)

#define BLUFI_TYPE_IS_DATA_NEG(type) (BLUFI_TYPE_IS_DATA((type)) && BLUFI_GET_SUBTYPE((type)) == BLUFI_TYPE_DATA_SUBTYPE_NEG)

#define BLUFI_TYPE_IS_DATA_ERROR_INFO(type) (BLUFI_TYPE_IS_DATA((type)) && BLUFI_GET_SUBTYPE((type)) == BLUFI_TYPE_DATA_SUBTYPE_ERROR_INFO)

#define MAX_CONN_COUNT 3

typedef struct {
    uint8_t type;
    uint8_t fc;
    uint8_t seq;
    uint8_t data_len;
    uint8_t data[0];
} blufi_hdr_t;

typedef struct {
    ln_trans_svr_desc_t desc;
    void (*on_connect)(void);
    void (*on_rx)(uint16_t attr_index, const void *data, size_t length);
} sys_ble_svr_t;

typedef struct {
    bool connected;
    uint8_t conn_id;
} conn_info_t;

typedef struct {
    sys_ble_svr_t *service;
    uint8_t init;
    uint8_t enable;
    uint8_t ccc; // character client config
} ble_svr_info_t;

static sys_ble_svr_t blufi_service;
static ble_svr_info_t g_ble_svr_info[] = {
    [SERVICE_INDEX_BLUFI - 1] = {
        .service = &blufi_service,
        .init = 0,
        .enable = 0,
        .ccc = 0,
    },
};

#define BLE_SVR_COUNT (sizeof(g_ble_svr_info) / sizeof(g_ble_svr_info[0]))

typedef struct {
    char dev_name[20];
    uint8_t uuid[2];
    uint8_t manufacturer_data[20];
    uint8_t manufacturer_data_len;
    uint8_t include_power;
    uint8_t adv_data[ADV_DATA_LEGACY_MAX];
    uint8_t adv_data_len;

    int role;
    conn_info_t conn[MAX_CONN_COUNT];
} ble_config_t;
static ble_config_t g_ble_cfg = {0};

typedef struct {
    uint8_t *data;
    uint16_t offset;
    uint16_t packet_len;
    uint16_t buf_size;
} blufi_packet_buffer_t;

struct {
    uint8_t send_seq;
    uint8_t recv_seq;
    blufi_packet_buffer_t pkt_buf;
    void (*on_connect)(void);
    void (*on_disconnect)(void);
    void (*on_get_ssid)(const char *ssid, int len);
    void (*on_get_passwd)(const char *ssid, int len);
    void (*on_reques_wifi_list)(void);
} blufi_ctx;

void sys_ble_config_init(void);

int sys_ble_get_role(void);
int sys_ble_init(int role);

int sys_ble_service_start(int svr_index);
int sys_ble_service_notify(uint8_t conn_id, int svr_index, uint16_t attr_index, const void *data, uint16_t data_len);

const char *sys_ble_get_dev_name(void);
void sys_ble_set_dev_name(const char *devname);
int sys_ble_adv_start(const char *name_format);

static void set_connected(uint8_t conn_id) {
    for (int i = 0; i < MAX_CONN_COUNT; i++) {
        if (!g_ble_cfg.conn[i].connected) {
            g_ble_cfg.conn[i].conn_id = conn_id;
            g_ble_cfg.conn[i].connected = true;
            break;
        }
    }
}

static void set_disconnected(uint8_t conn_id) {
    for (int i = 0; i < MAX_CONN_COUNT; i++) {
        if (g_ble_cfg.conn[i].connected && g_ble_cfg.conn[i].conn_id == conn_id) {
            g_ble_cfg.conn[i].connected = false;
            break;
        }
    }
}

void sys_ble_config_init(void) {
    g_ble_cfg.uuid[0] = 0xFF;
    g_ble_cfg.uuid[1] = 0xFF;
}

static void ble_evt_connected(void *arg) {
    ble_evt_connected_t *evt_conn = (ble_evt_connected_t *)arg;

    set_connected(evt_conn->conn_idx);

    LOG_I("ln_ble_connect conn_id=%d", evt_conn->conn_idx);

    if (!evt_conn->role) {
        ln_gatt_exc_mtu(evt_conn->conn_idx);

        ln_gap_set_le_pkt_size_t pkt_size;
        pkt_size.tx_octets = 251;
        pkt_size.tx_time = 2120;
        ln_gap_set_le_pkt_size(evt_conn->conn_idx, &pkt_size);

        OS_MsDelay(500);

        ln_ble_conn_param_t conn_param;
        conn_param.intv_min = 80;
        conn_param.intv_max = 90;
        conn_param.latency = 0;
        conn_param.time_out = 3000;
        ln_ble_conn_param_update(evt_conn->conn_idx, &conn_param);
    }

    for (size_t i = 0; i < BLE_SVR_COUNT; i++) {
        if (g_ble_svr_info[i].enable) {
            if (g_ble_svr_info[i].service->on_connect) {
                g_ble_svr_info[i].service->on_connect();
            }
        }
    }
}

static void ble_evt_disconnected(void *arg) {
    ble_evt_disconnected_t *evt_disconn = (ble_evt_disconnected_t *)arg;
    LOG_D("ln_ble_disconnect conn_id=%d", evt_disconn->conn_idx);

    set_disconnected(evt_disconn->conn_idx);
    if (blufi_ctx.on_disconnect) {
        blufi_ctx.on_disconnect();
    }

    if (g_ble_cfg.role == 2) {
        ln_ble_adv_start();
        LOG_I("adv start");
    }
}

static void ble_evt_write_req(void *arg) {
    ble_evt_gatt_write_req_t *req = (ble_evt_gatt_write_req_t *)arg;

    for (size_t i = 0; i < BLE_SVR_COUNT; i++) {
        if (req->handle >= g_ble_svr_info[i].service->desc.start_handle && req->handle < g_ble_svr_info[i].service->desc.start_handle + g_ble_svr_info[i].service->desc.att_count) {
            if (g_ble_svr_info[i].service->on_rx) {
                uint16_t attr_index = req->handle - g_ble_svr_info[i].service->desc.start_handle;
                g_ble_svr_info[i].service->on_rx(attr_index, req->value, req->length);
            }
            break;
        }
    }
}

int sys_ble_get_role(void) {
    return g_ble_cfg.role;
}

static ln_bd_addr_t *get_ble_addr(void) {
    static ln_bd_addr_t bt_addr = {0};
    static int inited = 0;

    if (inited == 0) {
        ln_kv_ble_app_init();

#ifdef BLE_USE_STATIC_ADDR
        ln_bd_addr_t def_addr = {BLE_DEFAULT_STATIC_ADDR};
        ln_bd_addr_t *kv_addr = ln_kv_ble_pub_addr_get();
        memcpy(&bt_addr, kv_addr, sizeof(ln_bd_addr_t));
        if (0 == memcmp(&bt_addr, &def_addr, LN_BD_ADDR_LEN)) {
            bt_addr.addr[0] = (unsigned char)(wlib_random_data_gen() & 255);
            bt_addr.addr[1] = (unsigned char)(rand() & 255);
            bt_addr.addr[2] = (unsigned char)(rand() & 255);
            bt_addr.addr[3] = (unsigned char)(rand() & 255);
            bt_addr.addr[4] = (unsigned char)(rand() & 255);
            bt_addr.addr[5] = 0xC0; // This address is random generated, so assign 0x11 => Static Random Address
        } else {
            memcpy(&bt_addr, kv_addr, sizeof(ln_bd_addr_t));
        }
#else
        ln_generate_random_mac(bt_addr.addr);
        bt_addr.addr[5] |= 0xC0; // This address is random generated, so assign 0x11 => Static Random Address
#endif

        inited = 1;
    }

    return &bt_addr;
}

static void ln_ble_stack_init(void) {
    ln_bd_addr_t *kv_addr = get_ble_addr();

    extern void rw_init(uint8_t mac[6]);
    rw_init(kv_addr->addr);

    // 2.host init
    ln_gap_app_init();
    ln_gatt_app_init();

    // 3.app component init
    ln_ble_conn_mgr_init();
    ln_ble_evt_mgr_init();
    ln_ble_smp_init();
    ln_ble_adv_mgr_init();
    ln_ble_scan_mgr_init();

    // ln_ble_trans_svr_init();
    // ln_ble_trans_cli_init();

    ln_rw_app_task_init();

    // 4.stack start
    ln_gap_reset();

    // advertising activity init
    adv_param_t *adv_param = &le_adv_mgr_info_get()->adv_param;
    adv_param->adv_type = GAPM_ADV_TYPE_LEGACY;
    adv_param->adv_prop = GAPM_ADV_PROP_UNDIR_CONN_MASK;
    ln_ble_adv_actv_creat(adv_param);
}

static void init_ble_once(void) {
    static int inited = 0;
    if (!inited) {
        sys_ble_config_init();
        ln_ble_stack_init();

        inited = 1;
    }
}

int sys_ble_init(int role) {
    if (role != 0 && role != 1 && role != 2) {
        return -1;
    }

    ble_config_t *cfg = &g_ble_cfg;

    if (role == cfg->role) {
        return 0;
    }

    if (role == 0) {
        if (cfg->role == 2) {
            ln_ble_disc_req(0);
            ln_ble_adv_stop();
            LOG_D("adv stop");
        }
        cfg->role = 0;

        ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_CONNECTED, NULL);
        ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_DISCONNECTED, NULL);
        ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_GATT_WRITE_REQ, NULL);
        return 0;
    }

    init_ble_once();

    cfg->role = role;

    ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_CONNECTED, ble_evt_connected);
    ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_DISCONNECTED, ble_evt_disconnected);

    if (role == 2) {
        ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_GATT_WRITE_REQ, ble_evt_write_req);
    } else {
        ln_ble_evt_mgr_reg_evt(BLE_EVT_ID_GATT_WRITE_REQ, NULL);
    }

    return 0;
}

static void update_adv_data_if_need(const char *name_format) {
    (void)name_format;
    if (g_ble_cfg.adv_data_len > 0) {
        return;
    }

    uint8_t *adv_data = g_ble_cfg.adv_data;
    char *dev_name = g_ble_cfg.dev_name;

    int index = 0;

    if (dev_name[0] == '\0') {
        snprintf(dev_name, sizeof(g_ble_cfg.dev_name) - 1, "BLUFI_%s", get_device_id_str());
    }

    int name_len = strlen(dev_name);

    if (name_len > (ADV_DATA_LEGACY_MAX - 2))
        name_len = ADV_DATA_LEGACY_MAX - 2;

    // dev name
    adv_data[index++] = name_len + 1;
    adv_data[index++] = GAP_AD_TYPE_COMPLETE_NAME;
    memcpy(&adv_data[index], dev_name, name_len);
    index += name_len;

    // 可选 TX Power（与参考设备保持一致）
    // if (g_ble_cfg.include_power) {
    //     adv_data[index++] = 2; // length
    //     adv_data[index++] = GAP_AD_TYPE_TRANSMIT_POWER;
    //     adv_data[index++] = 0x09;
    // }

    // uuid
    if (g_ble_cfg.uuid[0] != 0 || g_ble_cfg.uuid[1] != 0) {
        adv_data[index++] = 3;
        adv_data[index++] = GAP_AD_TYPE_COMPLETE_LIST_16_BIT_UUID;
        adv_data[index++] = g_ble_cfg.uuid[0];
        adv_data[index++] = g_ble_cfg.uuid[1];
    }

    // // manufacturer data
    // if (g_ble_cfg.manufacturer_data_len == 0) {
    //     // //FF FF:Company Identifier Code, 02:chip id, 00 01,device id.
    //     memcpy(g_ble_cfg.manufacturer_data, "\xFF\xFF\x02\x00\x01", 5);
    //     g_ble_cfg.manufacturer_data_len = 5;
    // }

    // if (g_ble_cfg.manufacturer_data_len > 0) {
    //     adv_data[index++] = g_ble_cfg.manufacturer_data_len + 1;
    //     adv_data[index++] = GAP_AD_TYPE_MANU_SPECIFIC_DATA;
    //     memcpy(&adv_data[index], g_ble_cfg.manufacturer_data, g_ble_cfg.manufacturer_data_len);
    //     index += g_ble_cfg.manufacturer_data_len;
    // }

    g_ble_cfg.adv_data_len = index;
}

int sys_ble_service_start(int svr_index) {
    int ret = 0;
    int count = 0;

    if (g_ble_cfg.role == 0) {
        return 0;
    }

    if (svr_index > 0) {
        if ((size_t)(svr_index - 1) < BLE_SVR_COUNT) {
            int i = svr_index - 1;
            if (!g_ble_svr_info[i].enable) {
                ret = ln_ble_trans_svr_add(&g_ble_svr_info[i].service->desc);
            }
            if (ret == 0) {
                g_ble_svr_info[i].enable = 1;
                count++;
            }
            LOG_I("%s %d, ret: %d", __func__, svr_index, ret);
        }
    } else {
        for (size_t i = 0; i < BLE_SVR_COUNT; i++) {
            if (!g_ble_svr_info[i].enable) {
                ret = ln_ble_trans_svr_add(&g_ble_svr_info[i].service->desc);
            }
            if (ret == 0) {
                g_ble_svr_info[i].enable = 1;
                count++;
            }
            LOG_I("%s %d, ret: %d", __func__,  i, ret);
        }
    }

    return count;
}

const char *sys_ble_get_dev_name(void) {
    update_adv_data_if_need(NULL);
    return g_ble_cfg.dev_name;
}

void sys_ble_set_dev_name(const char *devname) {
    snprintf(g_ble_cfg.dev_name, sizeof(g_ble_cfg.dev_name) - 1, "%s", devname);
    g_ble_cfg.adv_data_len = 0;
}

int sys_ble_adv_start(const char *name_format) {
    ln_adv_data_t adv_data_param;

    if (g_ble_cfg.role == 0) {
        return -1;
    }

    update_adv_data_if_need(name_format);

    adv_data_param.length = g_ble_cfg.adv_data_len;
    adv_data_param.data = g_ble_cfg.adv_data;
    ln_ble_adv_data_set(&adv_data_param);

    ln_bd_addr_t *ble_addr = get_ble_addr();
    uint8_t adv_data_len = 0;
    uint8_t adv_data[ADV_DATA_LEGACY_MAX] = {0};

    // add item ble_addr
    adv_data[0] = 6 + 1;
    adv_data[1] = GAP_AD_TYPE_LE_BT_ADDR;
    adv_data_len += 2;
    memcpy(&adv_data[2], ble_addr->addr, 6);
    adv_data_len += 6;

    adv_data_param.length = adv_data_len;
    adv_data_param.data = adv_data;
    ln_ble_adv_scan_rsp_data_set(&adv_data_param);

    ln_ble_adv_start();

    return 0;
}

int sys_ble_service_notify(uint8_t conn_id, int svr_index, uint16_t attr_index, const void *data, uint16_t data_len) {
    if (svr_index > 0 && (size_t)(svr_index - 1) < BLE_SVR_COUNT) {
        int i = svr_index - 1;
        if (g_ble_svr_info[i].enable) {
            ln_gatt_send_evt_cmd_t send_data;

            send_data.handle = g_ble_svr_info[i].service->desc.start_handle + attr_index;
            send_data.length = data_len;
            send_data.value = (void *)data;
            ln_gatt_send_ntf(conn_id, &send_data);
            OS_MsDelay(3);
            return 0;
        }
    }

    return -1;
}

enum trans_svc_att_idx {
    DATA_TRANS_DECL_SVC = 0,
    DATA_TRANS_DECL_CHAR_RX,
    DATA_TRANS_DECL_CHAR_RX_VAL,
    DATA_TRANS_DECL_CHAR_TX,
    DATA_TRANS_DECL_CHAR_TX_VAL,
    DATA_TRANS_DECL_CHAR_TX_CCC,

    DATA_TRANS_IDX_MAX,
};

// 0000FFFF-0000-1000-8000-00805F9B34FB
#define UUID_PRIMARY_SVR {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00, 0xff, 0xff, 0x00, 0x00}
// 0000FF01-0000-1000-8000-00805F9B34FB
#define UUID_RX {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00, 0x01, 0xff, 0x00, 0x00}
// 0000FF02-0000-1000-8000-00805F9B34FB
#define UUID_TX {0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00, 0x02, 0xff, 0x00, 0x00}

static const ln_attm_desc_t net_config_atts_db[] = {
    {
        .uuid = {0x00, 0x28},
        .perm = PERM_MASK_RD,
        .ext_perm = (0 << PERM_POS_UUID_LEN),
        .max_size = 0,
    },
    {
        .uuid = {0x03, 0x28},
        .perm = PERM_MASK_RD,
        .ext_perm = 0,
        .max_size = 0,
    },
    [DATA_TRANS_DECL_CHAR_RX_VAL] = {
        .uuid = UUID_RX,
        .perm = PERM_MASK_WRITE_REQ | PERM_MASK_WRITE_COMMAND | PERM_MASK_RD,
        .ext_perm = (2 << PERM_POS_UUID_LEN) | (1 << PERM_POS_RI),
        .max_size = CHAR_VAL_MAX_LEN,
    },
    {
        .uuid = {0x03, 0x28},
        .perm = PERM_MASK_RD,
        .ext_perm = 0,
        .max_size = 0,
    },
    [DATA_TRANS_DECL_CHAR_TX_VAL] = {
        .uuid = UUID_TX,
        .perm = PERM_MASK_NTF | PERM_MASK_RD,
        .ext_perm = (2 << PERM_POS_UUID_LEN) | (1 << PERM_POS_RI),
        .max_size = CHAR_VAL_MAX_LEN,
    },
    [DATA_TRANS_DECL_CHAR_TX_CCC] = {
        .uuid = {0x02, 0x29},
        .perm = PERM_MASK_WRITE_REQ | PERM_MASK_RD,
        .ext_perm = 0,
        .max_size = 0,
    },
};

static void blufi_packet_buffer_alloc(blufi_packet_buffer_t *pkt, uint16_t packet_len) {
    if (pkt->buf_size < packet_len) {
        if (pkt->data) {
            OS_Free(pkt->data);
        }

        pkt->data = (uint8_t *)OS_Malloc(packet_len);
        if (pkt->data == NULL) {
            LOG_E("Oops");
            return;
        }

        pkt->buf_size = packet_len;
    }

    pkt->packet_len = packet_len;
}

static uint8_t *blufi_packet_buffer_ptr(blufi_packet_buffer_t *pkt) {
    return pkt->data + pkt->offset;
}

static void blufi_on_connect(void) {
    blufi_ctx.send_seq = 0;
    blufi_ctx.recv_seq = 0;
    LOG_I("%s blufi on connect", __func__);
    if (blufi_ctx.on_connect) {
        blufi_ctx.on_connect();
    }
}

#define blufi_send_data_packet(subtype, data, len) blufi_send_packet(BLUFI_BUILD_TYPE(BLUFI_TYPE_DATA, subtype), data, len)
#define blufi_send_ctrl_packet(subtype, data, len) blufi_send_packet(BLUFI_BUILD_TYPE(BLUFI_TYPE_CTRL, subtype), data, len)

static int blufi_send_packet(uint8_t type, const uint8_t *data, int len) {
    int remain_len = len;
    uint8_t buf[DEF_BLE_MTU_SIZE];

    while (remain_len > 0) {
        blufi_hdr_t *hdr = (blufi_hdr_t *)buf;
        hdr->type = type;
        hdr->fc = BLUFI_FC_DIR_E2P;
        hdr->seq = blufi_ctx.send_seq++;

        uint16_t frag_size = DEF_BLE_MTU_SIZE - BLUFI_MTU_RESERVED_SIZE;
        if (remain_len > frag_size) {
            hdr->data_len = frag_size + 2;
            hdr->data[0] = remain_len & 0xff;
            hdr->data[1] = (remain_len >> 8) & 0xff;
            memcpy(hdr->data + 2, &data[len - remain_len], frag_size);
            hdr->fc |= BLUFI_FC_FRAG;
            remain_len -= (hdr->data_len - 2);
        } else {
            hdr->data_len = remain_len;
            memcpy(hdr->data, &data[len - remain_len], hdr->data_len);
            remain_len = 0;
        }

        sys_ble_service_notify(0, SERVICE_INDEX_BLUFI, DATA_TRANS_DECL_CHAR_TX_VAL,
                               hdr,
                               ((hdr->fc & BLUFI_FC_CHECK) ? hdr->data_len + sizeof(blufi_hdr_t) + 2 : hdr->data_len + sizeof(blufi_hdr_t)));
        LOG_D("[TX_PKT] Sent packet: type=0x%02x, data_len=%d, total_len=%d",
              hdr->type, hdr->data_len,
              hdr->data_len + sizeof(blufi_hdr_t) + ((hdr->fc & BLUFI_FC_CHECK) ? 2 : 0));
        // TODO: use seamphore to notify send result
    }

    return 0;
}

static void blufi_send_ack(uint8_t seq) {
    uint8_t data = seq;
    blufi_send_ctrl_packet(BLUFI_TYPE_CTRL_SUBTYPE_ACK, &data, 1);
}

static void blufi_on_complete_packet(uint8_t type, uint8_t *data, int len) {
    switch (BLUFI_GET_TYPE(type)) {
    case BLUFI_TYPE_CTRL: {
        switch (BLUFI_GET_SUBTYPE(type)) {
        case BLUFI_TYPE_CTRL_SUBTYPE_GET_VERSION: {
            uint8_t ver[2] = {BLUFI_VER_MAJOR, BLUFI_VER_MINOR};
            blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_REPLY_VERSION, &ver[0], sizeof(ver));
            break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_DISCONNECT_BLE: {
            LOG_I("%s blufi disconnect", __func__);
            break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_GET_WIFI_LIST: {
            LOG_I("%s requst wifi list", __func__);
            if (blufi_ctx.on_reques_wifi_list) {
                blufi_ctx.on_reques_wifi_list();
            }
            break;
        }
        default:
            LOG_W("not implemented blufi ctrl %d", BLUFI_GET_SUBTYPE(type));
            break;
        }
        break;
    }
    case BLUFI_TYPE_DATA: {
        switch (BLUFI_GET_SUBTYPE(type)) {
        case BLUFI_TYPE_DATA_SUBTYPE_NEG: {
            if (data && len > 0) {
                blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_NEG, data, len);
            }
            break;
        }
        case BLUFI_TYPE_DATA_SUBTYPE_STA_SSID: {
            LOG_I("%s get ssid:%s", __func__, data);
            if (blufi_ctx.on_get_ssid) {
                blufi_ctx.on_get_ssid((char *)data, len);
            }
            break;
        }
        case BLUFI_TYPE_DATA_SUBTYPE_STA_PASSWD: {
            LOG_I("%s get passwd:%s", __func__, data);
            if (blufi_ctx.on_get_passwd) {
                blufi_ctx.on_get_passwd((char *)data, len);
            }
            break;
        }
        default:
            LOG_W("not implemented blufi data %d", BLUFI_GET_SUBTYPE(type));
            break;
        }
        break;
    }
    default:
        break;
    }
}

static void blufi_on_recv(uint8_t *data, size_t len) {
    if (len < sizeof(blufi_hdr_t)) {
        LOG_E("invalid data length: %d", (int)len);
        return;
    }

    blufi_hdr_t *hdr = (blufi_hdr_t *)data;

    int target_data_len;

    if (BLUFI_FC_IS_CHECK(hdr->fc)) {
        target_data_len = hdr->data_len + 4 + 2; // Data + (Type + Frame Control + Sequence Number + Data Length) + Checksum
    } else {
        target_data_len = hdr->data_len + 4; // Data + (Type + Frame Control + Sequence Number + Data Length)
    }

    if (len != (size_t)target_data_len) {
        LOG_E("invalid data length: %d, expected: %d", (int)len, (int)target_data_len);
        return;
    }

    if (hdr->seq != blufi_ctx.recv_seq) {
        LOG_E("seq %d is not equal %d", (int)hdr->seq, (int)blufi_ctx.recv_seq);
        return;
    }

    blufi_ctx.recv_seq++;

    if (BLUFI_FC_IS_REQ_ACK(hdr->fc)) {
        blufi_send_ack(hdr->seq);
    }

    if (hdr->fc & BLUFI_FC_FRAG_MASK) {
        if (blufi_ctx.pkt_buf.offset == 0) {
            uint16_t total_len = hdr->data[0] | (((uint16_t)hdr->data[1]) << 8);
            blufi_packet_buffer_alloc(&blufi_ctx.pkt_buf, total_len);
        }

        if (blufi_ctx.pkt_buf.offset + hdr->data_len - 2 <= blufi_ctx.pkt_buf.packet_len) {
            memcpy(blufi_packet_buffer_ptr(&blufi_ctx.pkt_buf), hdr->data + 2, hdr->data_len - 2);
            blufi_ctx.pkt_buf.offset += (hdr->data_len - 2);
        } else {
            LOG_E("payload is longer than packet length, len %d", blufi_ctx.pkt_buf.packet_len);
            return;
        }
    } else {
        if (blufi_ctx.pkt_buf.offset > 0) { // previous pkt is frag
            /* payload length should be equal to total_len */
            if ((blufi_ctx.pkt_buf.offset + hdr->data_len) != blufi_ctx.pkt_buf.packet_len) {
                LOG_E("payload is longer than packet length, len %d", blufi_ctx.pkt_buf.packet_len);
                return;
            }
            memcpy(blufi_packet_buffer_ptr(&blufi_ctx.pkt_buf), hdr->data, hdr->data_len);

            blufi_on_complete_packet(hdr->type, blufi_ctx.pkt_buf.data, blufi_ctx.pkt_buf.packet_len);
            blufi_ctx.pkt_buf.offset = 0;
        } else {
            blufi_on_complete_packet(hdr->type, hdr->data, hdr->data_len);
        }
    }
}

static void blufi_on_rx(uint16_t attr_index, const void *data, size_t length) {
    if (attr_index == DATA_TRANS_DECL_CHAR_RX_VAL) {
        blufi_on_recv((uint8_t *)data, length);
    } else if (attr_index == DATA_TRANS_DECL_CHAR_TX_CCC) {
    }
}

static sys_ble_svr_t blufi_service = {
    .desc = {
        .start_handle = LN_ATT_INVALID_HANDLE,
        .svr_uuid_len = 16,
        .svr_uuid = UUID_PRIMARY_SVR,
        .att_count = sizeof(net_config_atts_db) / sizeof(net_config_atts_db[0]),
        .att_desc = (ln_attm_desc_t *)&net_config_atts_db,
    },
    .on_connect = blufi_on_connect,
    .on_rx = blufi_on_rx,
};

void blufi_net_config_start(void) {
    sys_ble_init(2);
    sys_ble_service_start(SERVICE_INDEX_BLUFI);
    sys_ble_adv_start("BLUFI_DEVICE");
}

void blufi_net_config_stop(void) {
    sys_ble_init(0);
}

void blufi_net_config_send_device_id(void) {
    blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_CUSTOM_DATA,
                           (uint8_t *)get_device_id_str(),
                           strlen(get_device_id_str()));
}

void blufi_net_config_send_device_info(void) {
    char json_str[96] = {0};

    snprintf(json_str, sizeof(json_str),
             "{\"deviceCode\":\"%s\",\"network.type\":\"wifi\"}",
             get_device_id_str());
    blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_CUSTOM_DATA,
                           (uint8_t *)json_str,
                           strlen(json_str));
    LOG_I("%s send custom data: %s", __func__, json_str);
}

void blufi_net_config_send_wifi_list(const ln_list_t *list, uint8_t node_count) {
    ap_info_node_t *pnode;
    uint8_t *data;
    int data_len = 0;

    uint32_t malloc_size = (1 + 1 + SSID_MAX_LEN) * node_count;
    data = OS_Malloc(malloc_size);
    if (data == NULL) {
        LOG_E("%s malloc data failed", __func__);
        return;
    }

    int ssid_record_list_nb = 0;
    char **ssid_record_list = OS_Malloc(node_count * sizeof(char *));
    if (ssid_record_list == NULL) {
        LOG_E("%s malloc ssid list failed", __func__);
        return;
    }

    LN_LIST_FOR_EACH_ENTRY(pnode, ap_info_node_t, list, list) {
        ap_info_t *ap_info = &pnode->info;
        uint32_t len = strlen((const char *)ap_info->ssid);
        if (len <= 0) {
            continue;
        }

        // check ssid repeat
        bool ssid_repeat = false;
        for (int i = 0; i < ssid_record_list_nb; ++i) {
            if (strcmp(ssid_record_list[i], ap_info->ssid) == 0) {
                ssid_repeat = true;
                break;
            }
        }
        if (ssid_repeat) {
            continue;
        }
        ssid_record_list[ssid_record_list_nb] = ap_info->ssid;
        ++ssid_record_list_nb;

        // append ssid to send packet {ssid_len, rssi, ssid[ssid_len]}
        data[data_len++] = len + 1;
        data[data_len++] = ap_info->rssi;
        memcpy(data + data_len, ap_info->ssid, len);
        data_len += len;

        LOG_I("ssid: %s, rssi: %d", ap_info->ssid, ap_info->rssi);
        if (data_len > (DEF_BLE_MTU_SIZE - 64)) {
            LOG_I("wifi list is too long");
            break;
        }
    }

    blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_WIFI_LIST, data, data_len);
    OS_Free(ssid_record_list);
    OS_Free(data);
}

void blufi_net_config_on_connect(void (*cb)(void)) {
    blufi_ctx.on_connect = cb;
}

void blufi_net_config_on_disconnect(void (*cb)(void)) {
    blufi_ctx.on_disconnect = cb;
}

void blufi_net_config_on_get_ssid(void (*cb)(const char *ssid, int len)) {
    blufi_ctx.on_get_ssid = cb;
}

void blufi_net_config_on_get_passwd(void (*cb)(const char *passwd, int len)) {
    blufi_ctx.on_get_passwd = cb;
}

void blufi_net_config_on_request_wifi_list(void (*cb)(void)) {
    blufi_ctx.on_reques_wifi_list = cb;
}
