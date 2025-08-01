#ifndef __COAPI_RECORD_H_
#define __COAPI_RECORD_H_

#ifdef __cplusplus
extern "C"
{
#endif
    #include <stdbool.h>

    typedef int (*cap_feed_cb)(char *buf, int size, int status);
    typedef int (*text_load_cb)(char *c_str, char *c_str_id);

    int cos_record_create(cap_feed_cb cap_cb);
    int cos_record_destroy(void);
    void cos_record_on_transmit_done(void (*cb)(bool succ));

#ifdef __cplusplus
} /* "C" */
#endif

#endif
