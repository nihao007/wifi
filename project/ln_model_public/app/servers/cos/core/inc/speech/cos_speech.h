#ifndef _COS_SPEECH_H_
#define _COS_SPEECH_H_

#ifdef __cplusplus
extern "C" {
#endif

void cos_speech_start(void);
void cos_speech_start_asr(void);
void cos_speech_start_text(char*(*text_speech_loop_cb)(void));
void cos_speech_stop(void);
void cos_voice_callback(void *arg, int type,int seqid);

#ifdef __cplusplus
} /* "C" */
#endif

#endif
