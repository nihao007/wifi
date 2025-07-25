#ifndef __SNTP_MANAGER_H
#define __SNTP_MANAGER_H

#ifdef __cplusplus
extern "C" {
#endif

void sntp_manager_init(void);

void sntp_manager_on_time_update(void (*cb)(void));

#ifdef __cplusplus
}
#endif

#endif /* __SNTP_MANAGER_H */