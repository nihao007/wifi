#ifndef __COS_AICMD_H_
#define __COS_AICMD_H_

#ifdef __cplusplus
extern "C" {
#endif
/*
 * 此回调接口为处理语音控制指令
 * 通过语音控制设备的动作
 * 可参考<coapi_app/src/cos_aicmd.c>实现，或者直接使用参考代码
 * 在对应的case里添加逻辑即可
 * 函数里面不能使用过于复杂的逻辑，尽量减少调用时间
 * 使用场景:  语音控制指令(cos_speech.c)/定时控制指令(cos_comm.c: timmer)
 */
void cos_cmd_ctrl_cb(int action, char *data);

#ifdef __cplusplus
} /* "C" */
#endif

#endif
