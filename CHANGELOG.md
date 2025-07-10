# CHANGELOG
---

## lightning-v2.0.0-r3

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
