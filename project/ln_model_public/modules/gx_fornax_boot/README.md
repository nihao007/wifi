## 升级框架介绍

### 对应代码

```
├── Makefile                        编译脚本
├── README.md                       帮助文档
├── bootfile                        bootfile 存放处，移植时无需修改
│   └── fornax_nre.boot
├── common                          通用库，移植时无需修改
│   └── crc.c
├── doc                             文档
│   ├── UART升级协议.drawio
│   ├── UART升级协议.jpg
│   ├── UART升级协议.pdf
│   └── uart.md
├── include                         公用头文件，移植时无需修改
│   ├── misc.h
│   ├── porting.h
│   ├── protocol.h
│   └── uart.h
├── main.c                          主程序入口
├── ovp_aiot_v1.2.3-r1.bin
├── ovp_aiot_v1.2.3-r2.bin
├── porting                         移植到其他平台时，需实现对应传输方式的 porting api
│   ├── porting_common.c            PC 端通用接口
│   └── porting_uart.c              Uart API
└── protocol.c                      Uart 下载协议，移植时无需修改
```

### 升级流程

* 针对的芯片：
    * Fornax：
* 选择串口号
* 初始化传输方式
* 发送 boot file
    * UART 下载协议见 doc/uart.md 及 protocol.c
* 下载固件
    * UART 下载协议见 doc/uart.md 及 protocol.c
* 传输完成

### 注意事项
  * 暂无

### 说明

* boot file：
  * 一个可运行的文件，由上位机通过 UART 下载到芯片，芯片运行该文件并跟上位机进行交互以完成下载等任务
