#ifndef _COAPI_FUNCHUB_H_
#define _COAPI_FUNCHUB_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 对所有功能进行统一定义，并且唯一ID标识，
 * 包括端云交互的功能，音频请求的功能，本地的功能, 运营功能等
 *
 * 本地功能：FUNC_ID_LOC_XXX
 * 端云交互：FUNC_ID_ECI_XXX
 * 音频请求：FUNC_ID_AREQ_XXX
 * 运营服务：FUNC_ID_OPT_SERVICE
 * 视频请求：FUNC_ID_VREQ_XXX
 *
 * connect: 本地功能：联网
 * aivoice: 端云交互：对话
 * entoch: 端云交互： 英翻中
 * chtoen: 端云交互： 中翻英
 * wechat: 端云交互： 微聊
 * volumeup: 本地功能： 音量加
 * volumedown: 本地功能： 音量减
 * prev: 本地功能： 上一曲
 * next: 本地功能： 下一曲
 * pause: 本地功能： 暂停
 * enevalu: 端云交互： 英文口语评测
 * snooze: 端云交互： 贪睡
 * weather: 端云交互： 天气信息
 * date: 端云交互：日期时间
 * story: 音频请求: 故事
 * song: 音频请求: 儿歌
 * english: 音频请求:  英语
 * poetry: 音频请求: 诗词
 * sinology: 音频请求: 　国学
 * habit: 音频请求: 　习惯
 * reset: 端云交互： 设备端发起恢复出厂设置，通知云端进行解绑，清除用户相关信息
 * collect: 端云交互： 收藏/删除收藏音频功能, 收藏当前播放的音频，收藏后在手机端(公众号/app)查看; 如果播放的是收藏列表的音频，在播放期间执行此接口则会从收藏列表删除当前的音频
 *      可以通过传入FUNC_ID与序号来指定具体分类以及从第几首开始播放： 如：data: {"funcid": xx, "index": xx } 这个参数非必须，如果没有传默认第一个分类第一曲开始。兼容之前只有“我的收藏”一个分类的做法
 * daliymedia: 音频请求： 每天随机的音频播放
 * playcollect: 端云交互： 播放收藏的内容
 * classical: 音频请求:  古典音乐
 * popular: 音频请求:  流行音乐
 * crosstalk: 音频请求:  相声
 * sketches: 音频请求:  小品
 * opera: 音频请求:  戏曲
 * audiobook: 音频请求:  有声书
 * history: 音频请求:  历史
 * health: 音频请求:  健康养生
 * edu chinese: 音频请求:  语文教材
 * edu math : 音频请求:  数学教材
 * edu english ：音频请求: 英语教材
 * edu physics ：音频请求: 物理教材
 * edu chemistry textbook：音频请求: 化学教材
 * edu biology textbook：音频请求: 生物教材
 * edu history  textbook：音频请求: 历史教材
 * edu geography textbook：音频请求: 地理教材
 * edu politics textbooks：音频请求: 政治教材
 * eng_dlg: 端云交互：英文对话 
 * aerq_news: 音频请求: 热点新闻
 * radio：音频请求: 电台, 电台参数按需选用 data {"类型":"国家台/省台/网络台", "省级": "广东","市级":"深圳","县级":"", "台名": "深圳交通台"} 不存在的参数留空; 通过data参数指定台名获取
 * content：音频请求:  根据音频ID获取内容
 * push：端云交互：关手机推送到设备端播放
 * poweroff： 端云交互：关机功能
 * audiores：音频资源
 * alarmlist：端云交互：闹钟列表信息,获取本台设备被设置的的所有闹钟列表信息(包括已关闭，但不包括已删除的)
 * transl_tts: 端云交互：输入文本,翻译成某个国家的语言并且TTS播报出来
 * opt_service: 运营功能/套餐查询
 * third_func: 第三方功能服务
 * skills: 技能中心
 * cohome_defpro: 家居默认属性,如86面板默认属性
 * news_broadcast: 新闻广播频道
 * oldman_channel: 老人频道
 * childen_channel: 少儿频道
 * wakeup_nearby: 就近唤醒系数上传
 * base_station_info: 基站信息，用于定位，如天气技能等
 * msg_notice: 云端消息通知
 * scan_record_upload: 扫读记录上传
 * intensive_review: 强化复习
 * skill_cldstarst: 云端技能状态重置
 * skill_momrec: 妈妈推荐
 * big_chinese: 大语文
 * big_english：大英语
 * 
 * acpt_eva_res_ch: 中国古诗词评测资源
 * 
 * 
 * word_segmentation：分词
 * oral_evaluation_content:口语评测内容
 * online_diction: 在线词典
 * ipa: 国际音标(international phonetic alphabet)
 * spell: 拼音学习
 * alphabet: 字母学习
 * cap: 古诗词学习(china ancient poems)
 * poretry: 酷诗词
 * radio_v2：音频请求V2版本
 * speech_plus: 支持流式结果的对话
 */
typedef enum {
   FUNC_ID_LOC_CONNECT             = 0,
   FUNC_ID_ECI_AIVOICE             = 1,
   FUNC_ID_ECI_ENTOCH              = 2,
   FUNC_ID_ECI_CHTOEN              = 3,
   FUNC_ID_ECI_WECHAT              = 4,
   FUNC_ID_LOC_VOLUMEUP            = 5,
   FUNC_ID_LOC_VOLUMEDOWN          = 6,
   FUNC_ID_LOC_PREV                = 7,
   FUNC_ID_LOC_NEXT                = 8,
   FUNC_ID_LOC_PAUSE               = 9,
   FUNC_ID_ECI_ENEVALU             = 10,
   FUNC_ID_ECI_SNOOZE              = 11,
   FUNC_ID_ECI_WEATHER             = 14,
   FUNC_ID_ECI_DATE                = 15,
   FUNC_ID_AREQ_STORY              = 16,
   FUNC_ID_AREQ_SONG               = 17,
   FUNC_ID_AREQ_ENGLISH            = 18,
   FUNC_ID_AREQ_POETRY             = 19,
   FUNC_ID_AREQ_SINOLOGY           = 20,
   FUNC_ID_AREQ_HABIT              = 21,
   FUNC_ID_ECI_RESET               = 22,
   FUNC_ID_ECI_COLLECT             = 23,
   FUNC_ID_ECI_DALIYMEDIA          = 24,
   FUNC_ID_ECI_PLAYCOLLECT         = 25,
   FUNC_ID_AREQ_CLASSICAL          = 26,
   FUNC_ID_AREQ_POPULAR            = 27,
   FUNC_ID_AREQ_CROSSTALK          = 28,
   FUNC_ID_AREQ_SKETCHES           = 29,
   FUNC_ID_AREQ_OPERA              = 30,
   FUNC_ID_AREQ_AUDIOBOOK          = 31,
   FUNC_ID_AREQ_HISTORY            = 32,
   FUNC_ID_AREQ_HEALTH             = 33,
   FUNC_ID_AREQ_EDU_CHINESE        = 34,
   FUNC_ID_AREQ_EDU_MATH           = 35,
   FUNC_ID_AREQ_EDU_ENGLISH        = 36,
   FUNC_ID_AREQ_EDU_PHYSICS        = 37,
   FUNC_ID_AREQ_EDU_CHEMISTRY      = 38,
   FUNC_ID_AREQ_EDU_BIOLOGY        = 39,
   FUNC_ID_AREQ_EDU_HISTORY        = 40,
   FUNC_ID_AREQ_EDU_GEOGRAPHY      = 41,
   FUNC_ID_AREQ_EDU_POLITICS       = 42,
   FUNC_ID_ECI_ENGDLG              = 43,
   FUNC_ID_AREQ_NEWS               = 44,
   FUNC_ID_AREQ_RADIO              = 45,
   FUNC_ID_AREQ_CONTENT            = 46,
   FUNC_ID_LOC_POWEROFF            = 47,
   FUNC_ID_ECI_AUDIORES            = 48,
   FUNC_ID_ECI_ALARMLIST           = 49,
   FUNC_ID_ECI_TRANSL_TTS          = 50,
   FUNC_ID_OPT_SERVICE             = 51,
   FUNC_ID_ECI_THIRD_FUNC          = 52,
   FUNC_ID_ECI_SKILLS              = 53,
   FUNC_ID_ECI_COHOME_DEFPRO       = 54,
   FUNC_ID_AREQ_NEWS_BROADCAST     = 55,
   FUNC_ID_AREQ_OLDMAN_CHANNEL     = 56,
   FUNC_ID_AREQ_CHILDEN_CHANNEL    = 57,
   FUNC_ID_ECI_WAKEUP_NEARBY       = 58,
   FUNC_ID_ECI_BASE_STATION_INFO   = 59,
   FUNC_ID_ECI_MSG_NOTICE          = 60,
   FUNC_ID_ECI_SCAN_RECORD_UPLOAD  = 61,
   FUNC_ID_ECI_INTENSIVE_REVIEW    = 62,
   FUNC_ID_ECI_SKILL_CLDSTARST     = 63,
   FUNC_ID_ECI_SKILL_MOMREC        = 64,/*旧枚举量，后期将废除该项*/
   FUNC_ID_AREQ_SKILL_MOMREC       = 64,/*使用新枚举量，后期仅保留该项*/
   FUNC_ID_ECI_BIG_CHINESE         = 65,/*旧枚举量，后期将废除该项*/
   FUNC_ID_AREQ_BIG_CHINESE        = 65,/*使用新枚举量，后期仅保留该项*/
   FUNC_ID_ECI_BIG_ENGLISH         = 66,/*旧枚举量，后期将废除该项*/
   FUNC_ID_AREQ_BIG_ENGLISH        = 66,/*使用新枚举量，后期仅保留该项*/
   FUNC_ID_ECI_ACPT_EVA_RES_CH     = 68,/*旧枚举量，后期将废除该项*/
   FUNC_ID_AREQ_ACPT_EVA_RES_CH    = 68,/*使用新枚举量，后期仅保留该项*/
   FUNC_ID_ECI_WORD_SEGMENTATION   = 73,
   FUNC_ID_ECI_ORA_EVA_CONTENT     = 74,
   FUNC_ID_ECI_ONLINE_DICTION      = 75,
   FUNC_ID_ECI_IPA                 = 77,
   FUNC_ID_ECI_SPELL               = 78,
   FUNC_ID_ECI_ALPHABET            = 79,
   FUNC_ID_ECI_CAP                 = 80,
   FUNC_ID_ECI_POETRY              = 81,
   FUNC_ID_AREQ_RADIO_V2           = 82,
   FUNC_ID_ECI_SPEECH_PLUS         = 83
} func_hub_id;

/**
 * @func: 功能id
 * @data: 对应功能id的数据json
 */
typedef struct {
    int func;
    char *data;
} funchub_info;

/*
 * 请求功能回调函数
 * @info 返回功能信息
 * @seq 返回请求序号ID，与coapi_funchub_start return值一致
 * @return
 **/
typedef void (*funchub_resp_cb)(funchub_info *info, int seq);

/**
 * @brief　功能请求接口
 * @func  要请求的功能ID
 * @data  reserve 参数
 * @return 0: success, -1: fail
 **/
int coapi_funchub_start(int func, char *data);

/**
 * @brief　功能请求接口初始化
 * @cb  请求的功能回调函数
 **/
void coapi_funchub_init(funchub_resp_cb cb);
int coapi_funchub_deinit(void);

#ifdef __cplusplus
} /* "C" */
#endif

#endif
