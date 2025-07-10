# LN882H SDK 简介

本 SDK 提供了 WIFI IoT 芯片（LN882H）实现 AI 大模型语音交互的解决方案，本方案与 GX8006 AI 语音芯片绑定开发。

# 环境配置

参见 `doc/lightningsemi_sdk_cross_build_setup.pdf` 文件搭建环境，本 SDK 支持 CMake+GCC 构建。

## 用户工程选择
工程以 `CMakeLists.txt` 文件进行组织，顶层的 `CMakeLists.txt` 选择了用户工程，参见顶层 `CMakeLists.txt` 中如下指令：

```
################################################################################
#########################   NOTE: select user project here  ####################
################################################################################
set(USER_PROJECT  wifi_mcu_basic_example)
```

## 用户工程编译

以脚本 `start_build.py` 开始编译动作。用法如下：

```
    *****************************  usage  *****************************
    argv[1] -- build action, such as clean/config/build/rebuild/jflash.
    Example:
                python3   start_build.py   rebuild
    *******************************************************************
```

- 清除结果： `python3  start_build.py  clean`
- 配置工程： `python3  start_build.py  config`
- 编译工程： `python3  start_build.py  build`
- 清除、配置、编译三合一： `python3  start_build.py  rebuild`

## 固件烧录

固件通过串口烧录，点击链接下载[亮牛串口烧录工具](https://gitee.com/lightningsemi/ln882h-document-collection/blob/master/4.%E7%83%A7%E5%BD%95%E5%B7%A5%E5%85%B7/%E4%B8%B2%E5%8F%A3%E7%83%A7%E5%BD%95)

- 按照标注顺序操作
- 烧录时需要在 BOOT 键按下状态下复位 MCU 使其进入烧录状态，开始烧录后可松开 BOOT 键

![烧录说明](doc/assert/image.png)
