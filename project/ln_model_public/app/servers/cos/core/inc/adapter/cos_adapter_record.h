#ifndef __COS_ADAPTER_RECORD_H_
#define __COS_ADAPTER_RECORD_H_

#ifdef __cplusplus
extern "C" {
#endif

int cos_adapter_record_to_file(void);
int cos_adapter_record_init(void);
void cos_adapter_record_exit(void);
int cos_adapter_record_rec_data_read(void *data,  unsigned int len);
int cos_adapter_record_rec_data_write(void *data,  unsigned int len);

#ifdef __cplusplus
} /* "C" */
#endif

#endif
