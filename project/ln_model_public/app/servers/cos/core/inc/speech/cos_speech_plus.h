#ifndef __COS_SPEECH_PLUS_H_
#define __COS_SPEECH_PLUS_H_

#ifdef __cplusplus
extern "C" {
#endif

void cos_speech_plus_res_pull_cbk(void *arg);
void cos_speech_plus_voice_callback(void *arg, int type, int seqid);

void cos_speech_plus_init(int with_content);
void cos_speech_plus_deinit(void);
void cos_speech_plus_start(void);
void cos_speech_plus_start_by_text(char* text);
void cos_speech_plus_cancel(void);
void speech_plus_tts_get(const char *tts_str);

int speech_plus_get_stat(void);

#ifdef __cplusplus
} /* "C" */


#endif

#endif
