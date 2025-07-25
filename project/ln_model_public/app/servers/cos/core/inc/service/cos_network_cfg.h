#ifndef __COS_NETWORK_CFG_H__
#define __COS_NETWORK_CFG_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "coapi_network.h"

//#define COAPI_NETWORK_CONFIG_TEST

void cos_network_config_start(network_mode_e mode);
void cos_network_config_stop(network_mode_e mode);
void cos_network_read_pcm_file_set(char *path);
network_mode_e cos_network_config_mode_get(void);
network_mode_e cos_network_config_mode_set(network_mode_e cfg_mode);

#ifdef __cplusplus
}
#endif

#endif
