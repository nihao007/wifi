#ifndef __COS_PLUSH_TOY_APP_H_
#define __COS_PLUSH_TOY_APP_H_

#include "cos_adapter_player.h"
#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

typedef void (*ai_res_txt_update_t)(char* txt_str);

void cos_plush_toy_app_init(void);

int cos_plush_toy_app_ai_speech_start(ai_res_txt_update_t res_txt_update);
void cos_plush_toy_app_ai_speech_start_res_txt_update(char* str);
void cos_plush_toy_app_on_connected(void (*cb)(bool connected));

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* __COAPI_PLAYER_H_ */
