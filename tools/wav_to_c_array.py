#!/usr/bin/env python3
"""
将 WAV 文件转换为 C 数组
用法: python wav_to_c_array.py input.wav output.c array_name
"""

import sys
import wave
import struct
import os

def wav_to_c_array(wav_file, output_file, array_name):
    try:
        # 打开 WAV 文件
        with wave.open(wav_file, 'rb') as wav:
            # 获取 WAV 文件的参数
            n_channels = wav.getnchannels()
            sample_width = wav.getsampwidth()
            frame_rate = wav.getframerate()
            n_frames = wav.getnframes()

            # 读取所有音频数据
            raw_data = wav.readframes(n_frames)

            # 打印 WAV 文件信息
            print(f"WAV 文件信息:")
            print(f"  通道数: {n_channels}")
            print(f"  采样宽度: {sample_width} 字节")
            print(f"  采样率: {frame_rate} Hz")
            print(f"  帧数: {n_frames}")
            print(f"  总数据大小: {len(raw_data)} 字节")

            # 将原始数据转换为字节数组
            data_bytes = bytearray(raw_data)

            # 写入 C 文件
            with open(output_file, 'w') as c_file:
                # 写入文件头
                c_file.write(f"/* 由 wav_to_c_array.py 自动生成 */\n")
                c_file.write(f"/* 源文件: {os.path.basename(wav_file)} */\n")
                c_file.write(f"/* 通道数: {n_channels}, 采样宽度: {sample_width} 字节, 采样率: {frame_rate} Hz */\n\n")

                # 写入数组定义
                c_file.write(f"const unsigned char {array_name}[] = {{\n    ")

                # 每行 16 个字节
                bytes_per_line = 16
                for i, byte in enumerate(data_bytes):
                    c_file.write(f"0x{byte:02x}")

                    # 添加分隔符
                    if i < len(data_bytes) - 1:
                        c_file.write(", ")

                    # 换行
                    if (i + 1) % bytes_per_line == 0 and i < len(data_bytes) - 1:
                        c_file.write("\n    ")

                c_file.write("\n};\n\n")

                # 写入数组大小
                c_file.write(f"const unsigned int {array_name}_size = sizeof({array_name});\n")

                # 写入 WAV 文件参数
                c_file.write(f"const unsigned int {array_name}_channels = {n_channels};\n")
                c_file.write(f"const unsigned int {array_name}_sample_width = {sample_width};\n")
                c_file.write(f"const unsigned int {array_name}_frame_rate = {frame_rate};\n")
                c_file.write(f"const unsigned int {array_name}_n_frames = {n_frames};\n")

            print(f"已成功将 WAV 文件转换为 C 数组，保存在 {output_file}")

    except Exception as e:
        print(f"错误: {e}")
        return False

    return True

def main():
    if len(sys.argv) != 4:
        print("用法: python wav_to_c_array.py input.wav output.c array_name")
        return

    wav_file = sys.argv[1]
    output_file = sys.argv[2]
    array_name = sys.argv[3]

    wav_to_c_array(wav_file, output_file, array_name)

if __name__ == "__main__":
    main()
