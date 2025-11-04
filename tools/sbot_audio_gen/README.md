# ln_model_public 音频文件生成工具

## 1. 项目概述
基于Python的音频处理工具，集成TTS语音合成、音频标准化和二进制格式打包功能。该工具能够从Excel表格读取配置，生成或处理音频，并输出二进制格式（.bin）和C头文件（.h）。

## 2. 核心功能
- **TTS语音合成**: 支持200+中英文说话人
- **音频标准化**: 音量归一化和参数优化
- **二进制格式**: SADB格式音频打包存储
- **批量处理**: 高效的多音频生成和管理

## 3. 安装和配置

### 3.1. 环境要求
- Python 3.10+
- pip包管理器

### 3.1. 安装依赖
```bash
pip install -r requirements.txt
或
./start_sbot_audio.sh
```

### 3.2. 配置文件
配置文件位于项目根目录的`config.xlsx`文件中，书写规则如下：
- 列定义

  | 列名 | 必填 | 说明 | 示例 |
  |------|------|------|------|
  | 事件ID | ✅ | 音频事件的唯一标识符 | 100 |
  | 音频格式 | ❌ | 音频流格式，默认opus，且当前仅支持opus | opus |
  | 音频帧长 | ❌ | 音频帧长度(ms)，20, 40(默认), 60 | 40 |
  | 音频文本 | ✅ | 要合成的文本内容 | "欢迎使用系统" |
  | 是否生成音频 | ✅ | 是否自动生成音频文件 | "是"/"否" |
  | 音频路径 | ❌ | 现有音频文件路径，仅支持WAV | "/path/audio.wav" |
  | 说话人 | ❌ | TTS说话人，默认moyunxuan_meet | "moyunxuan_meet" |
  | 音量 | ❌ | 音频音量(0-100)，默认100 | 100 |
  | 语速 | ❌ | 音频语速(0-100)，默认50 | 50 |

- 规则说明

  1. **事件ID**: 必须是正整数，可重复（在想要一个id随机播放两条音频时使用）
  2. **音频格式**: 可选，不填写默认为"opus"
  3. **音频帧长**: 必须填写，单位毫秒，仅支持20, 40, 60
  4. **音频文本**: 必须填写，当"是否生成音频"为"否"时仅用于注释
  5. **是否生成音频**: 必须填写"是"或"否"
  6. **音频路径**: 当"是否生成音频"为"否"时必须填写,格式只支持WAV
  7. **说话人**: 可选，不填写使用默认值"moyunxuan_meet"
  8. **音量**: 可选，使用默认值100
  9. **语速**: 可选，使用默认值50

## 4. 使用说明

使用`config.xlsx`配置文件或其它符合格式要求的`xlsx`进行批量音频生成：
```bash
./start_sbot_audio.sh config.xlsx
```

文件默认输出在output目录下，可参考lightning工程project/ln_model_public/app/servers/qiniu/mcp_server/mcp_tools/smart_toilet/audio_data.h进行使用。

## 5. 二进制格式说明(SADB)

阅读 docs/audio_data.c 源码

## 支持的说话人

### 中文说话人
```python
zh_speakers = ['cissy', 'emily', 'lucy', 'tina',
    'molinglong_meet', 'huazai_meet', 'caicai_meet', 'liyuansong_meet', 'moshuxin_meet', 'molingsha_meet', 'yuxin_meet', 'gjyg_meet', 'mochaoyue_meet', 'beier_meet', 'moshujun_meet', 'fantian_meet', 'baibianjianzhang_meet', 'mozuoyi_meet', 'mercury_yunxi', 'm091_meet', 'moxidu_meet', 'wasi_meet', 'xiaoruichen_meet', 'moqianxue_meet', 'billy_meet', 'm026_meet', 'modaji_meet', 'moxiaoman_meet', 'mozhengchun_meet', 'mobeigai_meet', 'mars_ailun', 'moxiaose_meet', 'mercury_yunye', 'molaotie_meet', 'moxiaowan_meet', 'mercury_xiaomo', 'moxiaoqi_meet', 'molingji_meet', 'xiaoqing_meet', 'mojunyi_meet', 'mojingtang_meet', 'murong_meet', 'mochuideng_meet', 'moxiaofan_meet', 'modisheng_meet', 'moaifei_meet', 'molingluo_meet', 'moshaolong_meet', 'mohongsheng_meet', 'moqingshu_meet', 'motianqi_meet', 'moyuji_meet', 'moxiaowannv_meet', 'motailong_meet', 'mercury_xiaoxiao', 'moguishu_meet', 'mojiaxuan_meet', 'moyingying_meet', 'boguang_meet', 'mowenya_meet', 'mars_laomei', 'mercury_xiaohan', 'mars_aiya', 'miaomiao_meet', 'wuhan037_meet', 'moyingtao_meet', 'mozhongling_meet', 'mars_aide', 'mars_guijie', 'mars_aiyuan', 'mars_aichu', 'moyangang_meet', 'venus_zhimeng', 'linger_meet', 'mars_cuijie', 'venus_zhijing_super', 'mocuishan_meet', 'lucy_meet', 'weiwei_meet', 'moyi_meet', 'moshutong_meet', 'mars_xiaoze', 'mars_aiming', 'mars_stella', 'mowanqing_meet', 'xiaoman_meet', 'mohexian_meet', 'F110_meet', 'mercury_xiaoxuan', 'mars_aixiang', 'mowanzhu_meet', 'mosumei_meet', 'xiaohu_meet', 'mercury_yunyang', 'moxinyi_meet', 'emily_meet', 'moyuxia_meet', 'xiaoshuang_meet', 'mars_dahu', 'M109_meet',
    'modongxie_meet', 'mars_aixia', 'mars_aimo', 'mobotong_meet', 'venus_zhiyu_super', 'mohongyi_meet', 'modongpo_meet', 'monihong_meet', 'lanxin_meet', 'mars_xiaoxian', 'mars_aihao', 'mars_ainan', 'aya_meet', 'mars_kenny', 'jinshilaoshi_meet', 'venus_zhitian', 'amo_meet', 'guangmingfemale_meet', 'mars_maoxiaomei', 'mars_aiye', 'mars_aimei', 'mowangshu_meet', 'mercury_xiaoyou', 'xiaoyan_meet', 'ajiao_meet', 'mars_stanley', 'mars_aida', 'qiqi_meet', 'mars_aijia', 'mosima_meet', 'mofangguan_meet', 'mars_aitong', 'liuneng_meet', 'venus_zhihui', 'mars_aiyue', 'king_meet', 'shizhongxian_meet', 'moguige_meet', 'modiaoge_meet', 'mogongshu_meet', 'lingling_meet', 'molixin_meet', 'mokasha_meet', 'venus_zhiwei', 'venus_zhikui', 'mars_xiaogang', 'mars_aishu', 'mowenshu_meet', 'monuandong_meet', 'mars_qiaowei', 'venus_zhina_super', 'mars_aiying', 'mercury_yunjhe', 'venus_zhirui', 'venus_zhibei', 'cissy_meet', 'venus_zhihua_super', 'mosiqi_meet', 'zhuanger_meet', 'mercury_xiaorui', 'mars_sicheng', 'mars_aicheng', 'moxiaonuan_meet', 'mars_aina', 'venus_zhixiaoyao_super', 'moqingxue_meet', 'mars_yaqun', 'venus_zhikai', 'mowaner_meet', 'alan_meet', 'shujun_meet', 'molaofeng_meet', 'mars_mashu', 'huier_meet', 'venus_zhigang', 'moqingzhao_meet', 'wenwen_meet', 'yuer_meet', 'mars_aibao', 'moxiaosheng_meet', 'venus_zhixuan', 'mercury_hsiaochen', 'venus_zhiqi_super',
    'momeixuan_meet', 'mojie_meet', 'venus_zhiyi', 'mochenxiang_meet', 'venus_zhiyun_super', 'mobailing_meet', 'venus_zhining', 'moyuefeng_meet', 'venus_zhiyun_sec_super', 'mars_rosa', 'venus_zhiyan_sec', 'venus_zhiyan', 'venus_zhimei_second', 'mars_xiaoyun', 'mars_jiajia', 'venus_zhiling_super', 'mercury_xiaoqiu', 'venus_zhixi', 'moshuihan_meet', 'venus_zhihong', 'mojiaxin_meet', 'venus_zhijie', 'venus_zhirong_super', 'moxuemei_meet', 'mars_aiqi', 'moyili_meet', 'lin_meet', 'momengpo_meet', 'lilinv_meet', 'molingyun_meet', 'mars_aishuo', 'moxie_meet', 'tina_meet', 'venus_zhimei_super', 'chunchun_meet', 'mars_jielidou', 'mars_aijing', 'mars_aiwei', 'mobeixuan_meet', 'mars_yina', 'venus_zhilian', 'mars_qingqing', 'yingqiong_meet', 'venus_zhike', 'venus_zhihao', 'cuteelve_meet', 'arou_meet', 'kuankuan_meet', 'mercury_xiaochen', 'minicai_meet', 'moduidui_meet', 'molingbing_meet', 'mohaotian_meet', 'monandi_meet', 'venus_zhifang', 'venus_zhidan', 'momoli_meet', 'mohuaan_meet', 'mercury_hsiaoyu', 'mars_taozi', 'jiuweihu_meet', 'morunyu_meet',
    'mercury_xiaoshuang', 'modinghong_meet', 'mowuji_meet', 'mercury_xiaoyan', 'venus_zhili_super', 'moningxiang_meet', 'molaojie_meet', 'mozhiying_meet', 'mosonglin_meet', 'mowenji_meet', 'moxiaoyi_meet', 'mowenbin_meet', 'moxiaobei_meet', 'momilu_meet', 'mosongyi_meet', 'mofeifan_meet', 'rap_meet', 'yangjingv_meet', 'moxiaomai_meet', 'mozhuge_meet', 'moxiaoling_meet', 'moxiaochan_meet', 'moxiaolo_meet', 'moxijing_meet', 'xiaomansha_meet', 'mowukong_meet', 'erlengzi_meet', 'xiaoqi_meet', 'moxiao_meet', 'moluoli_meet', 'moxiaoqim_meet', 'mozuoluo_meet', 'molingyu_meet', 'molingying_meet', 'moyuanqiao_meet', 'moqiao_meet', 'dapeng_meet', 'mercury_yunxi_global', 'gongjie_meet', 'mobada_meet', 'molingfei_meet', 'moxiaole_meet', 'mokeke_meet', 'modongye_meet', 'moziying_meet', 'moxiaoxi_meet', 'mercury_ln-xiaobei', 'mercury_yunhao', 'mercury_yunfeng', 'mercury_yunjian', 'mozhiyuan_meet', 'mobajie_meet', 'kuaibanxiaoge_meet', 'moqisong_meet', 'wangji_meet', 'moxiaodou_meet', 'mowanling_meet', 'molingfeng_meet', 'moxiaoqiao_meet', 'moxuanxiao_meet', 'moyuhao_meet', 'mojinyu_meet', 'mowenxuan_meet', 'mowutong_meet', 'moyuebin_meet', 'molingyum_meet', 'moxiaohua_meet', 'moxiaozhao_meet', 'moxiaodi_meet', 'moxiaoqif_meet', 'mowukongjs_meet', 'mozhengnan_meet', 'mozhiqi_meet', 'molinghua_meet', 'xiaochanshi_meet', 'mojuntao_meet', 'moshuqi_meet', 'mopeiqi_meet', 'mohongyi1_meet', 'sanleilaoshi_v2_meet', 'mohouyuan_meet', 'moyunxuan_meet', 'mozhixun_meet', 'jupiter_BV001', 'jupiter_BV025', 'jupiter_BV050', 'jupiter_BV063', 'jupiter_BV405', 'jupiter_BV005', 'jupiter_BV021', 'mercury_xiaomeng', 'mercury_yunxia', 'mercury_yunze', 'jupiter_BV107DialogMale', 'momanyu_meet', 'molajiao_meet', 'jupiter_BV102',
    'angela_meet'
]
```

### 英文说话人
```python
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
```

## 项目目录结构
```
sbot_audio_gen/
├── src/
│   └── audio/
│       ├── gen_wav.py          # TTS语音生成主模块
│       ├── wav_norm.py         # 音频标准化处理模块
│       └── ...                 # 其他音频处理模块
├── docs/
│   ├── audio_data.c           # 二进制格式解析实现
│   └── audio_data.h           # 二进制数据头文件
├── config.xlsx                # 配置文件
├── start_sbot_audio.sh        # 启动脚本
├── requirements.txt           # 依赖包列表
└── README.md                 # 项目说明文档
```
