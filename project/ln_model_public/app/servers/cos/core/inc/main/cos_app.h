#ifndef __COS_APP_H_
#define __COS_APP_H_

#ifdef __cplusplus
extern "C" {
#endif

int cos_register_status(void);
void cos_init(char *device_id, char *ssid, int nodevid);
int cos_deinit(void);
void cos_dev_bindcode_cb(int status, char *url, char *code, int seq);

#ifdef __cplusplus
} /* "C" */
#endif

#endif
