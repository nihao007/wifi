#include "blufi.h"
#include "blufi_port.h"
#include "network_manager.h"
#include "utils/reboot_trace/reboot_trace.h"
#include "utils/system_parameter.h"
#include "utils/sysparam_factory_setting.h"
#include "utils/ln_psk_calc.h"
#include "ln_utils.h"
#include "utils/debug/log.h"
#include "osal/osal.h"
#include "wifi.h"
#include "ln_wifi_err.h"
#include "cJSON.h"
#include "wifi_manager.h"
#include "configuration.h"
#include "board_info.h"
#include "utils/system_parameter.h"
#include "osal/osal.h"
#include "wifi_manager.h"
#include "gap.h"
#include "gattc_task.h"

#include "ln_ble_connection_manager.h"
#include "ln_ble_event_manager.h"
#include "ln_ble_advertising.h"
#include "ln_ble_app_kv.h"
#include "gap.h"
#include "gattc_task.h"
#include "gapm_task.h"
#include "ln_ble_gap.h"
#include "ln_ble_gatt.h"
#include "ln_ble_scan.h"
#include "ln_ble_smp.h"
#include "ln_ble_rw_app_task.h"
#include "event_groups.h"
#include "wifi_port.h"

#include "ln_ble_trans_server.h"

#define sys_at_printf(...)

#define SERVICE_INDEX_BLUFI 1

#define CHAR_VAL_MAX_LEN    1024

#define DEF_BLE_MTU_SIZE 20

typedef struct {
  ln_trans_svr_desc_t desc;

  void (*on_connect)(void);
  void (*on_rx)(uint16_t attr_index, const void* data, size_t length);
} sys_ble_svr_t;

void sys_ble_config_init(void);

int sys_ble_get_role(void);
int sys_ble_init(int role);

int sys_ble_service_start(int svr_index);
int sys_ble_service_notify(uint8_t conn_id, int svr_index, uint16_t attr_index, const void *data, uint16_t data_len);

const char *sys_ble_get_dev_name(void);
void sys_ble_set_dev_name(const char *devname);
int sys_ble_adv_start(const char *name_format);

#define TAG "ble"

#define BLE_STACK_SIZE 1024
#define MAX_CONN_COUNT 3

// defined in ble_net_cfg.c
extern sys_ble_svr_t blufi_service;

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

static ble_config_t g_ble_cfg = { 0 };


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
}

static void ble_evt_connected(void *arg) {
  ble_evt_connected_t * evt_conn = (ble_evt_connected_t *)arg;

  set_connected(evt_conn->conn_idx);

  LOG(LOG_LVL_TRACE, "ln_ble_connect conn_id=%d\r\n", evt_conn->conn_idx);

  if(!evt_conn->role) {
    ln_gatt_exc_mtu(evt_conn->conn_idx);

    ln_gap_set_le_pkt_size_t pkt_size;
    pkt_size.tx_octets = 251;
    pkt_size.tx_time   = 2120;
    ln_gap_set_le_pkt_size(evt_conn->conn_idx,  &pkt_size);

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
  // ln_at_ble_cfg *ble_cfg = ln_at_get_ble_cfg();
  LOG_D(TAG, "ln_ble_disconnect conn_id=%d", evt_disconn->conn_idx);

  set_disconnected(evt_disconn->conn_idx);

  // memset(&ble_cfg->cli_info, 0, sizeof(struct at_ble_cli_info_t));
  
  if (g_ble_cfg.role == 2) {
    ln_ble_adv_start();
    LOG_H(TAG, "adv start");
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
    if(0 == memcmp(&bt_addr, &def_addr, LN_BD_ADDR_LEN)) {
      bt_addr.addr[0] = (unsigned char) (wlib_random_data_gen() & 255);
      bt_addr.addr[1] = (unsigned char) (rand() & 255);
      bt_addr.addr[2] = (unsigned char) (rand() & 255);
      bt_addr.addr[3] = (unsigned char) (rand() & 255);
      bt_addr.addr[4] = (unsigned char) (rand() & 255);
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

static void ln_ble_stack_init(int role)
{
  ln_bd_addr_t *kv_addr = get_ble_addr();
  
    extern void rw_init(uint8_t mac[6]);
    rw_init(kv_addr->addr);

    //2.host init
    ln_gap_app_init();
    ln_gatt_app_init();

    //3.app component init
    ln_ble_conn_mgr_init();
    ln_ble_evt_mgr_init();
    ln_ble_smp_init();
    ln_ble_adv_mgr_init();
    ln_ble_scan_mgr_init();

    //ln_ble_trans_svr_init();
    //ln_ble_trans_cli_init();

  ln_rw_app_task_init();

  //4.stack start
  ln_gap_reset();

  uint8_t *mac = kv_addr->addr;
  LOG(LOG_LVL_INFO, "+--------------- ble stack init ok -----------+\r\n");
  LOG(LOG_LVL_INFO, "|ble role : %-22d            |\r\n",  role);
  LOG(LOG_LVL_INFO, "|ble mac  : [%02X:%02X:%02X:%02X:%02X:%02X] %-13s |\r\n", mac[5], mac[4], mac[3], mac[2], mac[1], mac[0], "");
  LOG(LOG_LVL_INFO, "+---------------------------------------------+\r\n");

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
    ln_ble_stack_init(2);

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
      LOG_H(TAG, "adv stop");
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
  if (g_ble_cfg.adv_data_len > 0) {
    return;
  }

  uint8_t *adv_data = g_ble_cfg.adv_data;
  char *dev_name = g_ble_cfg.dev_name;

  int index = 0;

  if (dev_name[0] == '\0') {
    ln_bd_addr_t *ble_addr = get_ble_addr();
    snprintf(dev_name, sizeof(g_ble_cfg.dev_name) - 1, "%s-%X%X", 
          name_format ? name_format : "LN_DEV",
          ble_addr->addr[1], ble_addr->addr[0]);
  }

  int name_len = strlen(dev_name);

  if (name_len > (ADV_DATA_LEGACY_MAX-2))
    name_len = ADV_DATA_LEGACY_MAX-2;

  // dev name
  adv_data[index++] = name_len + 1;
  adv_data[index++] = GAP_AD_TYPE_COMPLETE_NAME;
  memcpy(&adv_data[index], dev_name, name_len);
  index += name_len;

  // uuid
  if (g_ble_cfg.uuid[0] != 0 || g_ble_cfg.uuid[1] != 0) {
    adv_data[index++] = 3;
    adv_data[index++] = GAP_AD_TYPE_MORE_16_BIT_UUID;
    adv_data[index++] = g_ble_cfg.uuid[0];
    adv_data[index++] = g_ble_cfg.uuid[1];
  }

  // manufacturer data
  if (g_ble_cfg.manufacturer_data_len == 0) {
    // //FF FF:Company Identifier Code, 02:chip id, 00 01,device id.
    memcpy(g_ble_cfg.manufacturer_data, "\xFF\xFF\x02\x00\x01", 5);
    g_ble_cfg.manufacturer_data_len = 5;
  }

  if (g_ble_cfg.manufacturer_data_len > 0) {
    adv_data[index++] = g_ble_cfg.manufacturer_data_len + 1;
    adv_data[index++] = GAP_AD_TYPE_MANU_SPECIFIC_DATA;
    memcpy(&adv_data[index], g_ble_cfg.manufacturer_data, g_ble_cfg.manufacturer_data_len);
    index += g_ble_cfg.manufacturer_data_len;
  }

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
      LOG_I(TAG, "sys_ble_service_start %d, ret: %d", svr_index, ret);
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
      LOG_I(TAG, "sys_ble_service_start %d, ret: %d", i, ret);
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

static inline uint8_t hex_char_to_val(char c) {
  if (c >= '0' && c <= '9')
    return (uint8_t)(c - '0');
  if (c >= 'a' && c <= 'f')
    return (uint8_t)(10 + (c - 'a'));
  if (c >= 'A' && c <= 'F')
    return (uint8_t)(10 + (c - 'A'));
  return 0;
}

static inline uint8_t hex2byte(const char *hex) {
  return (hex_char_to_val(hex[0]) << 4) | hex_char_to_val(hex[1]);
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
      uint8_t send_len = 0;

      send_len = (data_len >= 128) ? 128 : data_len;
      send_data.handle = g_ble_svr_info[i].service->desc.start_handle + attr_index;
      send_data.length = send_len;
      send_data.value  = (void *)data;
      ln_gatt_send_ntf(conn_id, &send_data);
      OS_MsDelay(3);
      return 0;
    }
  }

  return -1;
}

#define AP_CONNECT_TIMEOUT 30000

// #define sys_at_printf(...)

enum trans_svc_att_idx
{
    DATA_TRANS_DECL_SVC = 0,
    DATA_TRANS_DECL_CHAR_RX,
    DATA_TRANS_DECL_CHAR_RX_VAL,
    DATA_TRANS_DECL_CHAR_TX,
    DATA_TRANS_DECL_CHAR_TX_VAL,
    DATA_TRANS_DECL_CHAR_TX_CCC,

    DATA_TRANS_IDX_MAX,
};

// 0000FFFF-0000-1000-8000-00805F9B34FB
#define UUID_PRIMARY_SVR      { 0xfb,0x34,0x9b,0x5f,0x80,0x00,0x00,0x80,0x00,0x10,0x00,0x00,0xff,0xff,0x00,0x00 }
// 0000FF01-0000-1000-8000-00805F9B34FB
#define UUID_RX               { 0xfb,0x34,0x9b,0x5f,0x80,0x00,0x00,0x80,0x00,0x10,0x00,0x00,0x01,0xff,0x00,0x00 }
// 0000FF02-0000-1000-8000-00805F9B34FB
#define UUID_TX               { 0xfb,0x34,0x9b,0x5f,0x80,0x00,0x00,0x80,0x00,0x10,0x00,0x00,0x02,0xff,0x00,0x00 }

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
    .uuid       = {0x03, 0x28},
    .perm       = PERM_MASK_RD,
    .ext_perm   = 0,
    .max_size   = 0,
  },
  [DATA_TRANS_DECL_CHAR_TX_VAL] = {
    .uuid       = UUID_TX,
    .perm       = PERM_MASK_NTF | PERM_MASK_RD,
    .ext_perm   = (2 << PERM_POS_UUID_LEN) | (1 << PERM_POS_RI),
    .max_size   = CHAR_VAL_MAX_LEN,
  },
  [DATA_TRANS_DECL_CHAR_TX_CCC] = {
    .uuid       = {0x02, 0x29},
    .perm       = PERM_MASK_WRITE_REQ | PERM_MASK_RD,
    .ext_perm    = 0,
    .max_size    = 0,
  },
};

static void blufi_on_connect(void);
static void blufi_on_rx(uint16_t attr_index, const void* data, size_t length);

sys_ble_svr_t blufi_service = {
  .desc = {
    .start_handle   = LN_ATT_INVALID_HANDLE,
    .svr_uuid_len   = 16,
    .svr_uuid       = UUID_PRIMARY_SVR,
    .att_count      = sizeof(net_config_atts_db)/sizeof(net_config_atts_db[0]),
    .att_desc       = (ln_attm_desc_t *)&net_config_atts_db,
  },
  .on_connect = blufi_on_connect,
  .on_rx = blufi_on_rx,
};


static void blufi_on_finish(void);
static void blufi_start_timer(void);
static void blufi_stop_timer(void);
static void blufi_on_recv(uint8_t *data, size_t len);
static void blufi_wifi_conn_report(uint8_t opmode, uint8_t sta_conn_state, uint8_t softap_conn_num,
              const uint8_t *bssid,
              const char *ssid,
              const char *pwd);
static void blufi_send_wifi_list(void);
static void blufi_send_error_info(uint8_t state);


static void blufi_on_rx(uint16_t attr_index, const void* data, size_t length) {
  if (attr_index == DATA_TRANS_DECL_CHAR_RX_VAL) {
    blufi_on_recv((uint8_t *)data, length);
  }
}

typedef struct {
  uint16_t id;
  uint8_t op_mode;
} ncfg_msg_t;

enum netcfg_msg_type {
  NETCFG_ID_SET_WIFI_MODE,
  NETCFG_ID_CONNECT_AP,
  NETCFG_ID_DISCONN_FROM_AP,
  NETCFG_ID_GET_WIFI_STATUS,
  NETCFG_ID_GET_WIFI_LIST,
  NETCFG_ID_DISCONNECT_BLE,

  NETCFG_ID_WIFI_CONNECTED,
  NETCFG_ID_FAIL,
  NETCFG_ID_TIMEOUT,
  NETCFG_ID_QUIT,
};

static uint8_t g_sta_bssid[BSSID_LEN] = {0};
static char g_sta_ssid[SSID_MAX_LEN] = {0};
static char g_sta_pwd[PASSWORD_MAX_LEN] = {0};

static wifi_sta_connect_t g_connect = {
  .ssid    = g_sta_ssid,
  .pwd     = g_sta_pwd,
  .bssid   = g_sta_bssid,
  .psk_value = NULL,
};

#define NETCFG_MSG_QUEUE_SIZE    (24)
static OS_Queue_t _msg_queue;

typedef struct {
  uint8_t *data;
  uint16_t offset;
  uint16_t packet_len;
  uint16_t buf_size;
} blufi_packet_buffer_t;

static void blufi_packet_buffer_alloc(blufi_packet_buffer_t *pkt, uint16_t packet_len) {
  if (pkt->buf_size < packet_len) {
    if (pkt->data) {
      OS_Free(pkt->data);
    }

    pkt->data = (uint8_t *)OS_Malloc(packet_len);
    if (pkt->data == NULL) {
      LOG_E(TAG, "Oops");
      return;
    }

    pkt->buf_size = packet_len;
  }

  pkt->packet_len = packet_len;
}

static uint8_t *blufi_packet_buffer_ptr(blufi_packet_buffer_t *pkt) {
  return pkt->data + pkt->offset;
}

typedef struct {
  uint8_t send_seq;
  uint8_t recv_seq;
  uint8_t sec_mode;
  blufi_packet_buffer_t pkt_buf;
  int (*encrypt)(uint8_t iv8, uint8_t *crypt_data, int crypt_len);
  int (*decrypt)(uint8_t iv8, uint8_t *crypt_data, int crypt_len);
  uint16_t (*checksum)(uint8_t iv8, uint8_t *data, int len);
  void (*negotiate_data_handler)(uint8_t *data, int len, uint8_t **output_data, int *output_len, bool *need_free);

  TimerHandle_t tmr;
  TaskHandle_t task_handle;
} blufi_context_t;

static blufi_context_t blufi_ctx;


#define _TASK_STACK_SIZE    (2*1024)

static void msg_send(uint16_t id, ncfg_msg_t *msg) {
  msg->id = id;
  if (_msg_queue.handle != NULL) {
    OS_QueueSend(&_msg_queue, msg, OS_WAIT_FOREVER);
  }
}

void blufi_on_connect_result(bool success) {
    ncfg_msg_t msg;
    msg_send(success ? NETCFG_ID_WIFI_CONNECTED : NETCFG_ID_FAIL, &msg);
}

static void netcfg_task_entry(void *params) {
  (void)params;

  sys_ble_init(2);
  sys_ble_service_start(SERVICE_INDEX_BLUFI);
  sys_ble_adv_start("BLUFI_DEVICE");

  ncfg_msg_t _msg;
  bool done = false;

  while (!done) {
    if (OS_OK == OS_QueueReceive(&_msg_queue, (void *)&_msg, OS_WAIT_FOREVER)) {
      LOG(LOG_LVL_INFO, "netcfg_task_entry msg id %d\r\n", _msg.id);
      switch(_msg.id) {
        case NETCFG_ID_SET_WIFI_MODE: {
          LOG_I(TAG, "set sta mode");
          break;
        }
        case NETCFG_ID_CONNECT_AP: {
          network_manager_got_credential(g_connect.ssid, g_connect.pwd);
          blufi_start_timer();
          break;
        }
        case NETCFG_ID_DISCONN_FROM_AP: {
          wifi_sta_disconnect();
          break;
        }
        case NETCFG_ID_GET_WIFI_STATUS: {
          uint8_t op_mode = 1; // STA

          uint8_t sta_conn_state = 0x03; 
          wifi_sta_status_t sta = WIFI_STA_STATUS_DISCONNECTED;
          wifi_get_sta_status(&sta);

          if (sta == WIFI_STA_STATUS_CONNECTING) {
            sta_conn_state = 0x02;
          } else if (sta == WIFI_STA_STATUS_CONNECTED) {
            sta_conn_state = 0x00;
          }

          const char    *ssid  = NULL;
          const uint8_t *bssid = NULL;

          if (WIFI_ERR_NONE != wifi_get_sta_conn_info(&ssid, &bssid)) {
            ssid = NULL;
            bssid = NULL;
          }

          blufi_wifi_conn_report(op_mode, sta_conn_state, 0, bssid, ssid, NULL);
          break;
        }
        case NETCFG_ID_GET_WIFI_LIST: {
          blufi_send_wifi_list();
          break;
        }
        case NETCFG_ID_DISCONNECT_BLE: {
          done = true;
          break;
        }
        case NETCFG_ID_WIFI_CONNECTED: {
          sysparam_sta_conn_cfg_update((const wifi_sta_connect_t *)&g_connect);

          sys_at_printf("ssid=%s\r\n",g_connect.ssid);
          sys_at_printf("password=%s\r\n",g_connect.pwd);

          const char    *ssid  = NULL;
          const uint8_t *bssid = NULL;

          if (WIFI_ERR_NONE != wifi_get_sta_conn_info(&ssid, &bssid)) {
            ssid = NULL;
            bssid = NULL;
          }

          blufi_wifi_conn_report(1, 0, 0, bssid, g_connect.ssid, g_connect.pwd);
          OS_MsDelay(100);
          goto __exit;
        }
        case NETCFG_ID_FAIL:
        case NETCFG_ID_TIMEOUT:
          sys_at_printf("+CWJAP:4\r\n");
          blufi_stop_timer();
          blufi_wifi_conn_report(1, 0x01, 0, NULL, NULL, NULL);
          break;
        case NETCFG_ID_QUIT:
          goto __exit;
        default:
          break;
      }
    }
  }

__exit:
  blufi_on_finish();
  OS_QueueDelete(&_msg_queue);
  sys_ble_init(0);

  blufi_ctx.task_handle = NULL;
  vTaskDelete(NULL);
}

bool blufi_net_config_task_is_running(void) {
  return blufi_ctx.task_handle != NULL;
}

bool blufi_net_config_task_start(void) {
  OS_QueueCreate(&_msg_queue, NETCFG_MSG_QUEUE_SIZE, sizeof(ncfg_msg_t));

  if (pdFALSE == xTaskCreate(netcfg_task_entry, "ble-netcfg", _TASK_STACK_SIZE / sizeof(StackType_t), NULL, OS_PRIORITY_BELOW_NORMAL, &blufi_ctx.task_handle)) {
    OS_QueueDelete(&_msg_queue);
    blufi_ctx.task_handle = NULL;
    return false;
  }

  return true;
}

void blufi_net_config_task_stop(void) {
  if (blufi_net_config_task_is_running()) {
    ncfg_msg_t msg;
    msg_send(NETCFG_ID_QUIT, &msg);
  }
}

static void blufi_stop_timer(void) {
  if (blufi_ctx.tmr) {
    xTimerDelete(blufi_ctx.tmr, portMAX_DELAY);
    blufi_ctx.tmr = NULL;
  }
}

static void timer_callback_wait_connect(TimerHandle_t pxTimer) {
  // sys_at_context_t *ctx = ( sys_at_context_t * ) pvTimerGetTimerID( pxTimer );

  ncfg_msg_t msg;
  msg_send(NETCFG_ID_TIMEOUT, &msg);
}

static void blufi_start_timer(void) {
  if (blufi_ctx.tmr == NULL) {
    blufi_ctx.tmr = xTimerCreate("timer-connect-ap",
                  OS_MSecsToTicks(AP_CONNECT_TIMEOUT),
                  pdFALSE,
                  NULL, // user data
                  timer_callback_wait_connect);
  }
  xTimerStart(blufi_ctx.tmr, portMAX_DELAY);
}

static void blufi_on_finish(void) {
  blufi_stop_timer();
}

static void blufi_on_connect(void) {
  blufi_ctx.send_seq = 0;
  blufi_ctx.recv_seq = 0;
}

#define blufi_send_data_packet(subtype, data, len) blufi_send_packet(BLUFI_BUILD_TYPE(BLUFI_TYPE_DATA, subtype), data, len)
#define blufi_send_ctrl_packet(subtype, data, len) blufi_send_packet(BLUFI_BUILD_TYPE(BLUFI_TYPE_CTRL, subtype), data, len)

static int blufi_send_packet(uint8_t type, uint8_t *data, int len) {
  int remain_len = len;
  uint16_t checksum;
  uint8_t buf[DEF_BLE_MTU_SIZE];

  while (remain_len > 0) {
    blufi_hdr_t *hdr = (blufi_hdr_t*)buf;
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

    if (BLUFI_TYPE_IS_CTRL(hdr->type)) {
      if ((blufi_ctx.sec_mode & BLUFI_CTRL_SEC_MODE_CHECK_MASK)
                    && blufi_ctx.checksum) {
        hdr->fc |= BLUFI_FC_CHECK;
        checksum = blufi_ctx.checksum(hdr->seq, &hdr->seq, hdr->data_len + 2);
        memcpy(&hdr->data[hdr->data_len], &checksum, 2);
      }
    } else if (!BLUFI_TYPE_IS_DATA_NEG(hdr->type) && !BLUFI_TYPE_IS_DATA_ERROR_INFO(hdr->type)) {
      if ((blufi_ctx.sec_mode & BLUFI_DATA_SEC_MODE_CHECK_MASK)
                    && blufi_ctx.checksum) {
        hdr->fc |= BLUFI_FC_CHECK;
        checksum = blufi_ctx.checksum(hdr->seq, &hdr->seq, hdr->data_len + 2);
        memcpy(&hdr->data[hdr->data_len], &checksum, 2);
      }

      if ((blufi_ctx.sec_mode & BLUFI_DATA_SEC_MODE_ENC_MASK)
                    && blufi_ctx.encrypt) {
        int ret = blufi_ctx.encrypt(hdr->seq, hdr->data, hdr->data_len);
        if (ret == hdr->data_len) { /* enc must be success and enc len must equal to plain len */
          hdr->fc |= BLUFI_FC_ENC;
        } else {
          LOG_E(TAG, "encrypt error %d", ret);
          return -1;
        }
      }
    }

    sys_ble_service_notify(0, SERVICE_INDEX_BLUFI, DATA_TRANS_DECL_CHAR_TX_VAL, 
        hdr,
        ((hdr->fc & BLUFI_FC_CHECK) ?
                           hdr->data_len + sizeof(blufi_hdr_t) + 2 :
                           hdr->data_len + sizeof(blufi_hdr_t)));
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
        case BLUFI_TYPE_CTRL_SUBTYPE_ACK:
          break;
        case BLUFI_TYPE_CTRL_SUBTYPE_SET_SEC_MODE:
          blufi_ctx.sec_mode = data[0];
          break;
        case BLUFI_TYPE_CTRL_SUBTYPE_SET_WIFI_OPMODE: {
          // 0 NULL
          // STA
          // AP
          // APSTA
          // NAN
          ncfg_msg_t msg;
          msg.op_mode = data[0];
          msg_send(NETCFG_ID_SET_WIFI_MODE, &msg);
          break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_CONN_TO_AP: {
          ncfg_msg_t msg;
          msg_send(NETCFG_ID_CONNECT_AP, &msg);
          break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_DISCONN_FROM_AP: {
          ncfg_msg_t msg;
          msg_send(NETCFG_ID_DISCONN_FROM_AP, &msg);
          break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_GET_WIFI_STATUS: {
          ncfg_msg_t msg;
          msg_send(NETCFG_ID_GET_WIFI_STATUS, &msg);
          break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_GET_VERSION: {
          uint8_t data[2] = { BLUFI_VER_MAJOR, BLUFI_VER_MINOR };
          blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_REPLY_VERSION, &data[0], sizeof(data));
          break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_DISCONNECT_BLE: {
          ncfg_msg_t msg;
          msg_send(NETCFG_ID_DISCONNECT_BLE, &msg);
          break;
        }
        case BLUFI_TYPE_CTRL_SUBTYPE_GET_WIFI_LIST: {
          ncfg_msg_t msg;
          msg_send(NETCFG_ID_GET_WIFI_LIST, &msg);
          break;
        }
        default:
          LOG_W(TAG, "not implemented blufi ctrl %d", BLUFI_GET_SUBTYPE(type));
          sys_at_printf("not implemented blufi ctrl %d\r\n", BLUFI_GET_SUBTYPE(type));
          break;
      }
      break;
    }
    case BLUFI_TYPE_DATA: {
      switch (BLUFI_GET_SUBTYPE(type)) {
        case BLUFI_TYPE_DATA_SUBTYPE_NEG: {
          uint8_t *output_data = NULL;
          int output_len = 0;
          bool need_free = false;

          if (blufi_ctx.negotiate_data_handler) {
            blufi_ctx.negotiate_data_handler(data, len, &output_data, &output_len, &need_free);
          }

          if (output_data && output_len > 0) {
            blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_NEG,
                             output_data, output_len);
          }
          break;
        }
        case BLUFI_TYPE_DATA_SUBTYPE_STA_BSSID:
          memcpy(g_sta_bssid, &data[0], 6);
          break;
        case BLUFI_TYPE_DATA_SUBTYPE_STA_SSID: {
          size_t ssid_len = len;
          if (ssid_len > sizeof(g_sta_ssid) - 1) {
            ssid_len = sizeof(g_sta_ssid) - 1;
          }
          memcpy(g_sta_ssid, &data[0], ssid_len);
          g_sta_ssid[ssid_len] = 0;
          sys_at_printf("SSID: %s\r\n", g_sta_ssid);
          break;
        }
        case BLUFI_TYPE_DATA_SUBTYPE_STA_PASSWD: {
          size_t pwd_len = len;
          if (pwd_len > sizeof(g_sta_pwd) - 1) {
            pwd_len = sizeof(g_sta_pwd) - 1;
          }
          memcpy(g_sta_pwd, &data[0], pwd_len);
          g_sta_pwd[pwd_len] = 0;
          sys_at_printf("PWD: %s\r\n", g_sta_pwd);
          break;
        }
        default:
          LOG_W(TAG, "not implemented blufi data %d", BLUFI_GET_SUBTYPE(type));
          sys_at_printf("not implemented blufi data %d\r\n", BLUFI_GET_SUBTYPE(type));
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
    LOG_E(TAG, "invalid data length: %d", (int)len);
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
    LOG_E(TAG, "invalid data length: %d, expected: %d", (int)len, (int)target_data_len);
    return;
  }

  uint16_t checksum, checksum_pkt;
  int ret;

  if (hdr->seq != blufi_ctx.recv_seq) {
    LOG_E(TAG, "seq %d is not equal %d\n", (int)hdr->seq, (int)blufi_ctx.recv_seq);
    return;
  }

  blufi_ctx.recv_seq++;

  if (BLUFI_FC_IS_ENC(hdr->fc) && blufi_ctx.decrypt) {
    ret = blufi_ctx.decrypt(hdr->seq, hdr->data, hdr->data_len);
    if (ret != hdr->data_len) { /* enc must be success and enc len must equal to plain len */
      LOG_E(TAG, "decrypt error %d", ret);
      return;
    }
  }

  if (BLUFI_FC_IS_CHECK(hdr->fc) && blufi_ctx.checksum) {
    checksum = blufi_ctx.checksum(hdr->seq, &hdr->seq, hdr->data_len + 2);
    checksum_pkt = hdr->data[hdr->data_len] | (((uint16_t) hdr->data[hdr->data_len + 1]) << 8);
    if (checksum != checksum_pkt) {
      LOG_E(TAG, "checksum error %04x, pkt %04x", checksum, checksum_pkt);
      return;
    }
  }

  if (BLUFI_FC_IS_REQ_ACK(hdr->fc)) {
    blufi_send_ack(hdr->seq);
  }

  if (hdr->fc & BLUFI_FC_FRAG_MASK) {
    if (blufi_ctx.pkt_buf.offset == 0) {
      uint16_t total_len = hdr->data[0] | (((uint16_t) hdr->data[1]) << 8);
      blufi_packet_buffer_alloc(&blufi_ctx.pkt_buf, total_len);
    }

    if (blufi_ctx.pkt_buf.offset + hdr->data_len  - 2 <= blufi_ctx.pkt_buf.packet_len){
      memcpy(blufi_packet_buffer_ptr(&blufi_ctx.pkt_buf), hdr->data + 2, hdr->data_len  - 2);
      blufi_ctx.pkt_buf.offset += (hdr->data_len - 2);
    } else {
      LOG_E(TAG, "payload is longer than packet length, len %d", blufi_ctx.pkt_buf.packet_len);
      return;
    }
  } else {
    if (blufi_ctx.pkt_buf.offset > 0) {   // previous pkt is frag
      /* payload length should be equal to total_len */
      if ((blufi_ctx.pkt_buf.offset + hdr->data_len) != blufi_ctx.pkt_buf.packet_len) {
        LOG_E(TAG, "payload is longer than packet length, len %d \n", blufi_ctx.pkt_buf.packet_len);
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

static void blufi_wifi_conn_report(uint8_t opmode, uint8_t sta_conn_state, uint8_t softap_conn_num,
        const uint8_t *bssid,
        const char *ssid,
        const char *pwd) {
  uint8_t *data;
  int data_len;
  uint8_t *p;

  int info_len = 0;
  int ssid_len = 0;
  int pwd_len = 0;

  if (bssid) {
    info_len += 2 + BSSID_LEN;
  }

  if (ssid) {
    ssid_len = strlen(ssid);
    info_len += 2 + ssid_len;
  }

  if (pwd) {
    pwd_len = strlen(pwd);
    info_len += 2 + pwd_len;
  }

  data_len = info_len + 3;
  p = data = OS_Malloc(data_len);
  if (data == NULL) {
    LOG_E(TAG, "Oops");
    return;
  }

  *p++ = opmode;
  *p++ = sta_conn_state;
  *p++ = softap_conn_num;

  if (bssid) {
    *p++ = BLUFI_TYPE_DATA_SUBTYPE_STA_BSSID;
    *p++ = BSSID_LEN;
    memcpy(p, bssid, BSSID_LEN);
    p += BSSID_LEN;
  }

  if (ssid) {
    *p++ = BLUFI_TYPE_DATA_SUBTYPE_STA_SSID;
    *p++ = ssid_len;
    memcpy(p, ssid, ssid_len);
    p += ssid_len;
  }

  if (pwd) {
    *p++ = BLUFI_TYPE_DATA_SUBTYPE_STA_PASSWD;
    *p++ = pwd_len;
    memcpy(p, pwd, pwd_len);
    p += pwd_len;
  }

  blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_WIFI_REP, data, data_len);
  OS_Free(data);
}

static void blufi_send_wifi_list(void) {
  ln_list_t *list;
  uint8_t node_count = 0;
  ap_info_node_t *pnode;

  uint8_t *data;
  int data_len;
  uint8_t *p;

  wifi_manager_ap_list_update_enable(LN_FALSE);
  wifi_manager_get_ap_list(&list, &node_count);

  LOG_D(TAG, "node_count %d", (int)node_count);

  // asset(SSID_MAX_LEN == 33)
  uint32_t malloc_size = (1 + 1 + SSID_MAX_LEN) * node_count;
  p = data = OS_Malloc(malloc_size);
  if (data == NULL) {
    wifi_manager_ap_list_update_enable(LN_TRUE);
    LOG_E(TAG, "Oops");
    return;
  }

  LN_LIST_FOR_EACH_ENTRY(pnode, ap_info_node_t, list,list)
  {
    ap_info_t *ap_info = &pnode->info;
    uint32_t len = strlen((const char *)ap_info->ssid);

    if (len > 0) {
      *p++ = len + 1; // length of ssid + rssi
      *p++ = ap_info->rssi;
      memcpy(p, ap_info->ssid, len);
      p = p + len;
    }
  }

  wifi_manager_ap_list_update_enable(LN_TRUE);

  data_len = (p - data);
  blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_WIFI_LIST, data, data_len);
  OS_Free(data);
}

void blufi_send_error_info(uint8_t state) {
  uint8_t data = state;
  blufi_send_data_packet(BLUFI_TYPE_DATA_SUBTYPE_ERROR_INFO, &data, 1);
}

void ble_app_task_creat(void) {
    blufi_net_config_task_start();
}

void ble_app_adv_stop(void) {
    blufi_net_config_task_stop();
}
