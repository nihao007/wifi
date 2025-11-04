#coding: utf-8

import os.path
import requests
import string
import re

en_speakers = [
    # 中英文
    'cissy', 'emily', 'lucy', 'tina',
    'huazai_meet', 'liyuansong_meet', 'mercury_yunxi', 'm091_meet', 'm026_meet', 'mars_ailun', 'mercury_yunye', 'mercury_xiaomo', 'mars_laomei', 'mercury_xiaohan', 'mars_aiya', 'wuhan037_meet', 'mars_aide', 'mars_guijie', 'mars_aiyuan', 'mars_aichu', 'venus_zhimeng', 'linger_meet', 'mars_cuijie', 'venus_zhijing_super', 'lucy_meet', 'mars_xiaoze', 'mars_aiming', 'mars_stella', 'F110_meet', 'mercury_xiaoxuan', 'mars_aixiang', 'xiaohu_meet', 'mercury_yunyang', 'emily_meet', 'mars_dahu', 'M109_meet',
    'mars_aixia', 'mars_aimo', 'venus_zhiyu_super', 'lanxin_meet', 'mars_xiaoxian', 'mars_aihao', 'mars_ainan', 'venus_zhitian', 'guangmingfemale_meet', 'mars_maoxiaomei', 'mars_aiye', 'mars_aimei', 'mercury_xiaoyou', 'mars_stanley', 'mars_aida', 'mars_aijia', 'mars_aitong', 'venus_zhihui', 'mars_aiyue', 'king_meet', 'venus_zhiwei', 'venus_zhikui', 'mars_xiaogang', 'mars_aishu', 'mars_qiaowei', 'venus_zhina_super', 'mars_aiying', 'mercury_yunjhe', 'venus_zhirui', 'venus_zhibei', 'cissy_meet', 'venus_zhihua_super', 'mercury_xiaorui', 'mars_sicheng', 'mars_aicheng', 'venus_zhixiaoyao_super', 'mars_yaqun', 'venus_zhikai', 'mars_mashu', 'venus_zhigang', 'venus_zhixuan', 'mercury_hsiaochen', 'venus_zhiqi_super',
    'venus_zhiyi', 'venus_zhiyun_super', 'venus_zhining', 'venus_zhiyun_sec_super', 'mars_rosa', 'venus_zhiyan_sec', 'venus_zhiyan', 'venus_zhimei_second', 'mars_xiaoyun', 'mars_jiajia', 'venus_zhiling_super', 'mercury_xiaoqiu', 'venus_zhixi', 'venus_zhihong', 'venus_zhijie', 'venus_zhirong_super', 'mars_aiqi', 'lin_meet', 'lilinv_meet', 'mars_aishuo', 'tina_meet', 'venus_zhimei_super', 'mars_jielidou', 'mars_aijing', 'mars_aiwei', 'venus_zhilian', 'mars_qingqing', 'yingqiong_meet', 'venus_zhike', 'venus_zhihao', 'venus_zhifang', 'venus_zhidan', 'mercury_hsiaoyu', 'jiuweihu_meet',
    'mercury_xiaoshuang', 'mercury_xiaoyan', 'venus_zhili_super', 'erlengzi_meet', 'dapeng_meet', 'mercury_yunxi_global', 'gongjie_meet', 'mercury_ln-xiaobei', 'mercury_yunhao', 'mercury_yunfeng', 'mercury_yunjian', 'jupiter_BV001', 'jupiter_BV025', 'jupiter_BV050', 'jupiter_BV063', 'jupiter_BV005', 'jupiter_BV021', 'mercury_xiaomeng', 'mercury_yunxia', 'mercury_yunze', 'jupiter_BV107DialogMale',
    # 纯英文
    'angela_meet', 'venus_wejack_super', 'venus_werose_super', 'mercury_aria', 'mercury_guy',
    'mercury_jenny', 'mercury_sam', 'mercury_chilemba', 'mercury_wayne', 'mercury_michelle',
    'mercury_ana', 'mercury_liam', 'mercury_clara', 'mercury_jacob', 'mercury_eric',
    'mercury_luna', 'mercury_mia', 'mercury_abeo', 'mercury_cora', 'mercury_ryan',
    'mercury_sonia', 'mercury_libby', 'mercury_ezinne', 'mercury_leah', 'mercury_molly',
    'mercury_imani', 'mercury_amber', 'mercury_james', 'mercury_ashley', 'mercury_monica',
    'mercury_luke', 'mercury_emily', 'mercury_elizabeth', 'mercury_yan', 'mercury_christopher',
    'mercury_brandon', 'mercury_elimu', 'mercury_mitchell', 'mercury_neerja', 'mercury_asilia',
    'mercury_connor', 'mercury_prabhat', 'mercury_sara', 'mercury_abbi', 'mercury_alfie',
    'mercury_bella', 'mercury_elliot', 'mercury_ethan', 'mercury_hollie', 'mercury_maisie',
    'mercury_noah', 'mercury_oliver', 'mercury_olivia', 'mercury_thomas', 'mercury_rosa',
    'mercury_jennymultilingual',
]

zh_speakers = ['cissy', 'emily', 'lucy', 'tina',
    'molinglong_meet', 'huazai_meet', 'caicai_meet', 'liyuansong_meet', 'moshuxin_meet', 'molingsha_meet', 'yuxin_meet', 'gjyg_meet', 'mochaoyue_meet', 'beier_meet', 'moshujun_meet', 'fantian_meet', 'baibianjianzhang_meet', 'mozuoyi_meet', 'mercury_yunxi', 'm091_meet', 'moxidu_meet', 'wasi_meet', 'xiaoruichen_meet', 'moqianxue_meet', 'billy_meet', 'm026_meet', 'modaji_meet', 'moxiaoman_meet', 'mozhengchun_meet', 'mobeigai_meet', 'mars_ailun', 'moxiaose_meet', 'mercury_yunye', 'molaotie_meet', 'moxiaowan_meet', 'mercury_xiaomo', 'moxiaoqi_meet', 'molingji_meet', 'xiaoqing_meet', 'mojunyi_meet', 'mojingtang_meet', 'murong_meet', 'mochuideng_meet', 'moxiaofan_meet', 'modisheng_meet', 'moaifei_meet', 'molingluo_meet', 'moshaolong_meet', 'mohongsheng_meet', 'moqingshu_meet', 'motianqi_meet', 'moyuji_meet', 'moxiaowannv_meet', 'motailong_meet', 'mercury_xiaoxiao', 'moguishu_meet', 'mojiaxuan_meet', 'moyingying_meet', 'boguang_meet', 'mowenya_meet', 'mars_laomei', 'mercury_xiaohan', 'mars_aiya', 'miaomiao_meet', 'wuhan037_meet', 'moyingtao_meet', 'mozhongling_meet', 'mars_aide', 'mars_guijie', 'mars_aiyuan', 'mars_aichu', 'moyangang_meet', 'venus_zhimeng', 'linger_meet', 'mars_cuijie', 'venus_zhijing_super', 'mocuishan_meet', 'lucy_meet', 'weiwei_meet', 'moyi_meet', 'moshutong_meet', 'mars_xiaoze', 'mars_aiming', 'mars_stella', 'mowanqing_meet', 'xiaoman_meet', 'mohexian_meet', 'F110_meet', 'mercury_xiaoxuan', 'mars_aixiang', 'mowanzhu_meet', 'mosumei_meet', 'xiaohu_meet', 'mercury_yunyang', 'moxinyi_meet', 'emily_meet', 'moyuxia_meet', 'xiaoshuang_meet', 'mars_dahu', 'M109_meet',
    'modongxie_meet', 'mars_aixia', 'mars_aimo', 'mobotong_meet', 'venus_zhiyu_super', 'mohongyi_meet', 'modongpo_meet', 'monihong_meet', 'lanxin_meet', 'mars_xiaoxian', 'mars_aihao', 'mars_ainan', 'aya_meet', 'mars_kenny', 'jinshilaoshi_meet', 'venus_zhitian', 'amo_meet', 'guangmingfemale_meet', 'mars_maoxiaomei', 'mars_aiye', 'mars_aimei', 'mowangshu_meet', 'mercury_xiaoyou', 'xiaoyan_meet', 'ajiao_meet', 'mars_stanley', 'mars_aida', 'qiqi_meet', 'mars_aijia', 'mosima_meet', 'mofangguan_meet', 'mars_aitong', 'liuneng_meet', 'venus_zhihui', 'mars_aiyue', 'king_meet', 'shizhongxian_meet', 'moguige_meet', 'modiaoge_meet', 'mogongshu_meet', 'lingling_meet', 'molixin_meet', 'mokasha_meet', 'venus_zhiwei', 'venus_zhikui', 'mars_xiaogang', 'mars_aishu', 'mowenshu_meet', 'monuandong_meet', 'mars_qiaowei', 'venus_zhina_super', 'mars_aiying', 'mercury_yunjhe', 'venus_zhirui', 'venus_zhibei', 'cissy_meet', 'venus_zhihua_super', 'mosiqi_meet', 'zhuanger_meet', 'mercury_xiaorui', 'mars_sicheng', 'mars_aicheng', 'moxiaonuan_meet', 'mars_aina', 'venus_zhixiaoyao_super', 'moqingxue_meet', 'mars_yaqun', 'venus_zhikai', 'mowaner_meet', 'alan_meet', 'shujun_meet', 'molaofeng_meet', 'mars_mashu', 'huier_meet', 'venus_zhigang', 'moqingzhao_meet', 'wenwen_meet', 'yuer_meet', 'mars_aibao', 'moxiaosheng_meet', 'venus_zhixuan', 'mercury_hsiaochen', 'venus_zhiqi_super',
    'momeixuan_meet', 'mojie_meet', 'venus_zhiyi', 'mochenxiang_meet', 'venus_zhiyun_super', 'mobailing_meet', 'venus_zhining', 'moyuefeng_meet', 'venus_zhiyun_sec_super', 'mars_rosa', 'venus_zhiyan_sec', 'venus_zhiyan', 'venus_zhimei_second', 'mars_xiaoyun', 'mars_jiajia', 'venus_zhiling_super', 'mercury_xiaoqiu', 'venus_zhixi', 'moshuihan_meet', 'venus_zhihong', 'mojiaxin_meet', 'venus_zhijie', 'venus_zhirong_super', 'moxuemei_meet', 'mars_aiqi', 'moyili_meet', 'lin_meet', 'momengpo_meet', 'lilinv_meet', 'molingyun_meet', 'mars_aishuo', 'moxie_meet', 'tina_meet', 'venus_zhimei_super', 'chunchun_meet', 'mars_jielidou', 'mars_aijing', 'mars_aiwei', 'mobeixuan_meet', 'mars_yina', 'venus_zhilian', 'mars_qingqing', 'yingqiong_meet', 'venus_zhike', 'venus_zhihao', 'cuteelve_meet', 'arou_meet', 'kuankuan_meet', 'mercury_xiaochen', 'minicai_meet', 'moduidui_meet', 'molingbing_meet', 'mohaotian_meet', 'monandi_meet', 'venus_zhifang', 'venus_zhidan', 'momoli_meet', 'mohuaan_meet', 'mercury_hsiaoyu', 'mars_taozi', 'jiuweihu_meet', 'morunyu_meet',
    'mercury_xiaoshuang', 'modinghong_meet', 'mowuji_meet', 'mercury_xiaoyan', 'venus_zhili_super', 'moningxiang_meet', 'molaojie_meet', 'mozhiying_meet', 'mosonglin_meet', 'mowenji_meet', 'moxiaoyi_meet', 'mowenbin_meet', 'moxiaobei_meet', 'momilu_meet', 'mosongyi_meet', 'mofeifan_meet', 'rap_meet', 'yangjingv_meet', 'moxiaomai_meet', 'mozhuge_meet', 'moxiaoling_meet', 'moxiaochan_meet', 'moxiaolo_meet', 'moxijing_meet', 'xiaomansha_meet', 'mowukong_meet', 'erlengzi_meet', 'xiaoqi_meet', 'moxiao_meet', 'moluoli_meet', 'moxiaoqim_meet', 'mozuoluo_meet', 'molingyu_meet', 'molingying_meet', 'moyuanqiao_meet', 'moqiao_meet', 'dapeng_meet', 'mercury_yunxi_global', 'gongjie_meet', 'mobada_meet', 'molingfei_meet', 'moxiaole_meet', 'mokeke_meet', 'modongye_meet', 'moziying_meet', 'moxiaoxi_meet', 'mercury_ln-xiaobei', 'mercury_yunhao', 'mercury_yunfeng', 'mercury_yunjian', 'mozhiyuan_meet', 'mobajie_meet', 'kuaibanxiaoge_meet', 'moqisong_meet', 'wangji_meet', 'moxiaodou_meet', 'mowanling_meet', 'molingfeng_meet', 'moxiaoqiao_meet', 'moxuanxiao_meet', 'moyuhao_meet', 'mojinyu_meet', 'mowenxuan_meet', 'mowutong_meet', 'moyuebin_meet', 'molingyum_meet', 'moxiaohua_meet', 'moxiaozhao_meet', 'moxiaodi_meet', 'moxiaoqif_meet', 'mowukongjs_meet', 'mozhengnan_meet', 'mozhiqi_meet', 'molinghua_meet', 'xiaochanshi_meet', 'mojuntao_meet', 'moshuqi_meet', 'mopeiqi_meet', 'mohongyi1_meet', 'sanleilaoshi_v2_meet', 'mohouyuan_meet', 'moyunxuan_meet', 'mozhixun_meet', 'jupiter_BV001', 'jupiter_BV025', 'jupiter_BV050', 'jupiter_BV063', 'jupiter_BV405', 'jupiter_BV005', 'jupiter_BV021', 'mercury_xiaomeng', 'mercury_yunxia', 'mercury_yunze', 'jupiter_BV107DialogMale', 'momanyu_meet', 'molajiao_meet', 'jupiter_BV102',
    'angela_meet' # 老外中文
]


def is_english_text(text):
    en_list = string.ascii_letters + string.digits + string.punctuation + string.whitespace
    for t in text:
        if t not in en_list:
            return False
    return True


def add_reduce_audio_pause_labels(s):
    """
        功能:
                * 添加减小音频停顿标签
        参数:
                * 输入字符串 s
        返回值:
                * 添加标签后的字符串
    """
    s = s.strip()
    # 定义中文和英文标点的正则表达式
    pattern = r'(?<!^)([，。！？、；：“”‘’《》【】（）{}[\]<>.,!?\'\"-])(?!$)'
    # 使用正则表达式替换标点符号
    result = re.sub(pattern, r'</w>\1<w>', s)
    result = f"<w>{result}</w>"
    return result



def gen_wav(text, volume, speed, speaker, wav_name):
    server_url = 'http://218.75.120.100:4999/api/synthesize_multi' # 外网
    # server_url = 'http://192.168.110.250:4999/api/synthesize_multi' # 内网

    if not (0 <= volume <= 100):
        print('volume %d error' % volume)
        return
    if not (0 <= speed <= 100):
        print('speed %d error' % speed)
        return

    if is_english_text(text):
        language = 'en'
        speakers = en_speakers
    else:
        language = 'zh'
        speakers = zh_speakers

    if speaker not in speakers:
        print('%s speaker %s not found' % (language, speaker))
        return

    dir_name = os.path.dirname(wav_name)
    if dir_name and not os.path.isdir(dir_name):
        os.makedirs(dir_name)


    #不加标签最大字符数为 432
    no_lab_max_str_num = 432
    #加标签最大字符数为 106
    lab_max_str_num = 106
    #print(len(add_reduce_audio_pause_labels(text)))
    if len(add_reduce_audio_pause_labels(text)) <= lab_max_str_num:
        #减小不必要停顿
        #print(f"加标签后字符数: {len(add_reduce_audio_pause_labels(text))}, 在最大 {lab_max_str_num} 范围内，可以加标签")
        text = add_reduce_audio_pause_labels(text)
    if len(text) > no_lab_max_str_num:
        raise ValueError(f"\033[0;36;31m[TTS gen wav]: 错误! 字符: {text} 数量: {len(text)} 超出 API 最大字符数: {no_lab_max_str_num}\033[0m")


    with requests.Session() as session:
        data = {
            'text': text,
            'voice_index': speakers.index(speaker),
            'voice_num': 1,
            'wav_type': 'all',
            'platform': 'mobvoi',
            'language': language,
            'with_style': False,
            'volume': volume,
            'speed': speed,
            }
        r = session.post(url=server_url, data=data, verify=False)
        with open(wav_name, 'wb') as f:
            f.write(r.content)

if __name__ == '__main__':
    text = '欢迎使用国芯微语音识别芯片'
    print(text)
    speed = 50
    volume = 80
    for timbre in zh_speakers:
        gen_wav(text, volume, speed, timbre, f'{timbre}_{text}.wav')

    #print(len(text))
    #speed = 50
    #volume = 50
    #gen_wav(text, volume, speed, 'moyunxuan_meet', 'output/moyunxuan_meet_vol%d_speed%d.wav' % (volume, speed)) # 魔芸萱 甜美女生
    #speed = 80
    #volume = 70
    #gen_wav(text, volume, speed, 'moyunxuan_meet', 'output/moyunxuan_meet_vol%d_speed%d.wav' % (volume, speed)) # 魔芸萱 甜美女生
    #speed = 20
    #volume = 10
    #gen_wav(text, volume, speed, 'moyunxuan_meet', 'output/moyunxuan_meet_vol%d_speed%d.wav' % (volume, speed)) # 魔芸萱 甜美女生
    #speed = 20
    #volume = 70
    #gen_wav(text, volume, speed, 'moyunxuan_meet', 'output/moyunxuan_meet_vol%d_speed%d.wav' % (volume, speed)) # 魔芸萱 甜美女生
    #speed = 5
    #volume = 80
    #gen_wav(text, volume, speed, 'moqingxue_meet', 'output/moqingxue_meet.wav') # 魔晴雪 可爱女生
    #speed = 100
    #volume = 30
    #gen_wav(text, volume, speed, 'caicai_meet', 'output/caicai_meet.wav') # 采采 甜美女生
    #speed = 90
    #volume = 80
    #gen_wav(text, volume, speed, 'billy_meet', 'output/billy_meet.wav') # 魔小杰 甜美男生
    #speed = 80
    #volume = 10
    #gen_wav(text, volume, speed, 'yuxin_meet', 'output/yuxin_meet.wav') # 于新 磁性男生
    #speed = 20
    #volume = 50
    #gen_wav(text, volume, speed, 'moxiaofan_meet', 'output/moxiaofan_meet.wav') # 魔小凡 阳光少年
