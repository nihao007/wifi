#!/usr/bin/env python3
# -*- coding: utf-8 -*-

"""
MCU Simulator for UART Protocol Testing

This script simulates the MCU side of the UART communication protocol
to test the module-side logic implemented in usr_app_core.c.
"""

import serial
import random
import argparse

# Command definitions from uart_protocol.h
FRAME_FIRST = 0xA7

# Sub-command definitions
SLINK_CMD_QUERY         = 0x01
SLINK_CMD_SET_DATA      = 0x02
SLINK_CMD_GET_CHKSUM    = 0x03
SLINK_CMD_SET_CLEAR     = 0x04

g_serial = None

# 发送命令的函数
def send_command(cmd, data=[]):
    global g_serial
    frame = bytearray()
    frame.extend(b'\xa7')  # 帧头
    data_len = 1 + len(data)       # 数据长度
    frame.extend(data_len.to_bytes(1))  # 数据长度
    frame.extend((0xFF - data_len).to_bytes(1))  # 数据长度
    frame.append(cmd)          # 命令字
    frame.extend(data)         # 数据
    checksum = sum(frame) % 256  # 计算校验和
    frame.append(checksum)     # 校验和

    # 打印帧信息
    print("[Upper->MCU] Transmit Frame Info:")
    print(f"  Data Length: {data_len}")

    # 打印数据内容
    if data_len > 0:
        data_str = " ".join([f"0x{b:02X}" for b in data])
        print(f"  Data: {data_str}")
    else:
        print("  Data: <empty>")

    print(f"  Checksum: 0x{checksum:02X}")
    print(f"  Total bytes: {len(frame)}")

    g_serial.write(frame)

# 接收响应的函数
def receive_response(timeout=1.0):
    global g_serial
    # 设置超时时间
    g_serial.timeout = timeout

    # 读取帧头
    response = g_serial.read(1)
    if len(response) < 1 or response != b'\xa7':
        if len(response) > 0:
            print(f"Invalid header: {response.hex()}")
        return None

    # 读取数据长度
    len_bytes = g_serial.read(1)
    if len(len_bytes) < 1:
        print("Timeout reading data length")
        return None
    data_len = int.from_bytes(len_bytes)

    len_inv_bytes = g_serial.read(1)
    if len(len_inv_bytes) < 1:
        print("Timeout reading data length inv")
        return None
    data_len_inv = int.from_bytes(len_inv_bytes)

    if data_len + data_len_inv != 0xFF:
        print("data length invalid")
        return None

    # 读取数据
    data = g_serial.read(data_len)
    if len(data) < data_len:
        print(f"Timeout reading data: expected {data_len}, got {len(data)}")
        return None

    # 读取校验和
    checksum_bytes = g_serial.read(1)
    if len(checksum_bytes) < 1:
        print("Timeout reading checksum")
        return None
    checksum = checksum_bytes[0]

    # 计算校验和
    frame = bytearray()
    frame.extend(b'\xa7')
    frame.extend(data_len.to_bytes())
    frame.extend(data_len_inv.to_bytes())
    frame.extend(data)
    calculated_checksum = sum(frame) % 256

    # 验证校验和
    if calculated_checksum != checksum:
        print(f"Checksum error: calculated 0x{calculated_checksum:02X}, received 0x{checksum:02X}")
        return None

    # 打印接收到的帧信息
    print("[MCU->Upper] Received Frame Info:")
    print(f"  Data Length: {data_len}")

    # 打印数据内容
    if data_len > 0:
        data_str = " ".join([f"0x{b:02X}" for b in data])
        print(f"  Data: {data_str}")
    else:
        print("  Data: <empty>")

    print(f"  Checksum: 0x{checksum:02X}")

    return data

def random_array(min_length=20, max_length=100):
    """
    Generate a random byte array of random length.
    
    Args:
        min_length (int): Minimum length of the array. Default is 20 bytes.
        max_length (int): Maximum length of the array. Default is 100 bytes.
        
    Returns:
        bytearray: Random byte array with values between 0-255.
    """
    # Determine random length within specified range
    length = random.randint(min_length, max_length)
    
    # Create and fill a bytearray with random values
    data = bytearray(length)
    for i in range(length):
        data[i] = random.randint(0, 255)

    return data


# 发送MCU版本号
def do_query():
    send_command(SLINK_CMD_QUERY)
    data = receive_response()
    print(f"send query data:{data}")

def do_bench(bench_cnt=100):
    send_command(SLINK_CMD_SET_CLEAR)
    receive_response()
    chksum = 0
    for _ in range(bench_cnt):
        data = random_array(20, 128)
        chksum += sum(data)
        send_command(SLINK_CMD_SET_DATA, data)
        receive_response()
    send_command(SLINK_CMD_GET_CHKSUM)
    data = receive_response()
    print(f"send query data: {' '.join(f'{b:02X}' for b in data)} chksum: {chksum:04X}")

def byte_array_sum(data):
    """
    计算字节数组的和
    
    Args:
        data (bytearray or list): 字节数组
        
    Returns:
        int: 总和
        str: 十六进制表示的总和
    """
    total = sum(data)
    return total, f"0x{total:X}"

# 主函数
def main():
    # 解析命令行参数
    parser = argparse.ArgumentParser(description='SerialLink Benchmark Upper')
    parser.add_argument('--port', type=str, default='/dev/ttyUSB0', help='Serial port')
    parser.add_argument('--baudrate', type=int, default=115200, help='Baudrate')
    parser.add_argument('--query', action='store_true', help='Query mcu connection')
    parser.add_argument('--bench', type=int, help='Start bench test with specified number of packets')

    # # 假设有这样的数据
    # data = bytearray([0xD4, 0x6C, 0xB6, 0x73, 0xB0, 0x3A, 0x0E, 0x65, 0x7C, 0xF8, 0xC9, 0xD1, 0x26, 0xE3, 0x94, 0xAD, 0x03, 0x83, 0x00, 0xB7, 0xAB])
    # sum_value, hex_sum = byte_array_sum(data)

    # print(f"总和: {sum_value} (0x{sum_value:X})")

    # return

    args = parser.parse_args()

    print(f"[MCU] Starting benchmark on {args.port} at {args.baudrate} baud")

    try:
        global g_serial
        # 初始化串口
        g_serial = serial.Serial(args.port, args.baudrate, timeout=1)

        if args.query:
            print(f"do query {args.query}")
            do_query()
        elif (args.bench):
            print(f"do bench {args.bench}")
            do_bench(args.bench)

    except serial.SerialException as e:
        print(f"Serial port error: {e}")
    except Exception as e:
        print(f"Error: {e}")
        import traceback
        traceback.print_exc()
    finally:
        # 关闭串口
        if g_serial is not None and g_serial.is_open:
            g_serial.close()
            print("Serial port closed")

        print("Benchmark stopped")

if __name__ == "__main__":
    main()
