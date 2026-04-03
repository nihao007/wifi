# CHANGELOG
---

## lightning-v2.4.0-r1

- 更新 fornax 芯片 .boot 文件，修复个别芯片 uart 下载失败问题 **[必须更新]**
- 优化音量控制的MCP描述，使云端控制音量能力加强
- 七牛云
  - 解决由于云端返回参数格式变化导致的连接异常问题
  - 支持七牛OTA
  - 增加七牛云 OTA 和 小程序配网 使用说明文档，见 doc/qiniu/

## lightning-v2.3.0-r1

* 更新 opus tools 工具，同步最新开发包里的opus tools工具，用于882上生成opus本地音频使用
* 支持 tools/sbot_audio_gen 工具生成本地播放文件，需要project/ln_model_public/CMakeLists.txt设置使用CONFIG_USE_AUDIO_RES_V2
* 支持七牛云
* 更新酷旗云的keil工程文件
* 酷旗打断对话体验优化，酷旗打断优化，目前可以打断播放列表
* 集成ln882h基于http的ota
* 上传酷旗修正死机问题的库
* cos上传mcp控制茶吧机的功能

## lightning-v2.2.0-r1

* 修复其他模式激活vad后切换到随意对话模式下无法响应vad的问题
* 上传mcp控制音量增加减小代码
* 讯飞对接，维护连接建立和断开，支持二次连接
* 修复base64解码错误导致的opus数据异常
    * 讯飞下发的第一包数据较长，超过了解码的buffer长度，导致返回的buffer和olen不可用
    * 增加了解码buffer的长度，增加相关调试和错误log
* 修复cos打断问题
    * 修复cos http线程在打断后未释放fd导致多次打断系统socket调用错误的问题
    * 修复cos recoder录音不足320字节并且没有收到fin包时未对齐320字节的问题
    * 屏蔽长按对话模式下，双击按键切换模式时额外产生的按键释放导致的停止录音事件
    * sbot player增加frame队列清理接口，修复切换播放器指令和启停播放指令的顺序问题
    * 修复cos处理audio fin时长时间占用cpu导致的mic stop未及时下发导致的vad再次拉起的问题，通过延迟cos处理fin规避
    * 修复frame未及时清理导致的本地播报下发完毕，frame下发前切换播放器格式导致本地播报被打断的问题
* 讯飞云对接
    * 默认关闭ws的日志
    * audio pipeline 增加 frame offset 用于处理带长度的opus数据
    * 使用流控参数对接新版讯飞云平台
* 优化打断体验
    * 酷旗云无法支持流式对话的打断检测，基于端侧实现打断逻辑的判断
    * 基于打断事件及时清理缓冲
    * 启用酷旗云时禁用随意对话模式
* 重构cos adapter recoder，优化tts反应慢的问题
* 修复无法打断的问题
    * 打断后及时退出http下载线程，防止同一句柄重复创建线程
    * 打断后标记opus和mp3数据流为终止，防止解码模块认为数据不够导致无法继续执行
    * 修复云端播报队列溢出导致的内存泄露问题，并增加相关警告日志
    * 修复停止包处理错误的问题
* 修复io流控的宏定义错误
* 上传酷旗小程序配网代码 server增加pre-init接口，用于提前setup环境

## lightning-v2.1.0-r1

* 支持小智重定向到本地PC工具，支持录音和推流用于测试
* 修复云端与语音芯片状态不同步的问题
    * wifi芯片复位后，主动复位语音芯片，保持状态同步
    * wifi芯片收到云端结束对话后，主动复位语音芯片的vad状态
* 修复网络异常导致的发送队列阻塞，修复连接异常断开后LED仍然亮着的问题
* 默认使用io流控
* 增加MP3解码demo，支持基础的helix和minimp3解码
* 酷旗云对接
    * 云端分别下发opus和mp3的数据的处理逻辑开发
    * 增加实际播放状态维护，切换播放格式时等待之前的数据播完再切，防止尾音截断
* mp3 解码流内存问题修复，mixer sample数量错误导致合并错误，resample sample size错误导致内存越界
* os queue增加peek支持
* 增加内存分配调试信息trace
    * 通过CONFIG_DEBUG_MALLOC_TRACE_ENABLE控制开启
    * 通过CONFIG_DEBUG_MALLOC_TRACE_THRESHOLD限制追踪的分配区域大小
* 增加helix源码，使用helix代替minimp3，评估内存和解码算力
    * MP3解码使用helix
    * 修复mixer异常通道处理问题
    * 修复smartbot player流控问题，仅允许队列中存在一帧播报数据
* mp3解码开发
    * 修正多线程audio stream操作导致的异常
    * 调通MP3数据流pipeline通道，优化MP3dec的栈，将大内存变量修改为static，优化audio process线程栈空间
    * MP3解码和重采样集成，增加mixer，混合双通道音频为单通道
    * 修复cos server端的finsh标志位传递错误导致的解码线程无法退出
* ulog更新宏开关控制，将LOG_HEX纳入DEBUG级别管理

## lightning-v2.0.0-r6

* 修复句首丢字和句尾多字，增加单工问答模式
* 更新各个对话模式下的配置
* 优化 audio buffer的实现，改进为 audio stream
* 音频处理开发
    * 解耦server\audio\smartbot模块
    * audio processor 开发，搭建 MP3 decoder、MP3 resample、Opus bypass 处理模块
    * 修复酷旗server编译警告，修复minimp3编译警告
    * audio pipeline 开发，调通xiaozhi和cos的opus bypass
* 增加ulog
* 增加 linearbuffer
* 增加vad灵敏度调节指令
* 增加宏定义，开启录音功能，搭配上位机使用

## lightning-v2.0.0-r5

* 修复多次切换模式后，唤醒对话异常的问题
* 增加小内存管理算法
* 增加mp3 decoder源码
* 对接酷旗云，整合多个云端编译架构,默认启用小智云，通过修改project下的set(SERVER_IMPL xiaozhi)修改，当前支持 xiaozhi\cos\xunfei
* 增加网络波动检测与提示
* 优化模式播报
* 默认设置小智作为云端，临时优化唤醒播报的延迟
* 对接讯飞云
    * 增加 sntp 网络授时
    * 增加讯飞鉴权
    * 建立 websocket 连接，完成json交互开发，opus上行正常，下行音频未播放成功
    * 优化构建脚本，针对不同云端添加对应编译宏
* 防止音量调到最低导致产生无法播报的错觉，限制音量最低为10
* 修复切换模式无法打断云端播报的问题，解耦smartbot和server两个模块
* 修复授权代码错误，导致assert
* 增加语音大模型版本号定义
* 修复本地播报问题 1. 修复连续播报本地会发生截断 2. 修复复位后，第一段本地播报没有声音
* 修复配网按键逻辑错误，增加长按延迟，目前设置为4s长按进入配网

## lightning-v2.0.0-r4

* 支持小智MCP
* 支持动态切换播放格式
* 支持io流控，在满足 io 条件的情况下，支持限制最小发送间隔，目前默认配置为10ms

## lightning-v2.0.0-r3

* 增加 OTA 支持

## lightning-v2.0.0-r2

* smartbot 波特率调整到1M
* 修复波特率提升后暴露的问题
* 更换串口DMA接收逻辑，使用DMA Continuous 模式，配合timer定时采样 rx buffer

## lightning-v2.0.0-r1

* v2.0.0 WiFi大模型方案软件重构
* 增加全局setting组件管理固化参数
* 重构 smartbot 逻辑，优化 4K 内存，异步处理 slave 的数据帧
* 重构播放器逻辑，支持队列播放本地音频
* 更新配网按键定义，smartbot、netconfig 两个模块统一通过 button 组件管理按键动作
* 增加一些错误日志，优化队列深度
* server端重构为异步方式，简化接口
* 优化内存，重构授权模块的逻辑，复用内存，当前可用47k
* 支持宏切换是否开启授权，默认关闭
* 更新MbedTLS配置（极个别服务器仅支持RSA加密套件）

## lightning-v1.2.0-r1

* 支持通过语音调整音量（基于云端大模型）
* 增加授权

## lightning-v1.1.1-r3

* 更新配网协议，适配新版 BLE 配网小程序
* 添加 OTA-ACTIVATE，优化 HTTPS 内存占用
* 增加并更新 HTTP 客户端

## lightning-v1.1.1-r2

* 增加按键切换对话模式功能，更新相关参数配置
* 优化 SDK 构建中的警告
* 更新 VAD 参数配置，调整 MIC 增益
* 增加按键处理和 MultiButton 源码

## lightning-v1.1.1-r1

* 优化 CMake 构建日志显示
* 集成 BLE 配网，支持 CMake 构建
* 更新 lwIP 参数以节省内存，使用硬件随机数
* 增加 ADC 测试 demo
