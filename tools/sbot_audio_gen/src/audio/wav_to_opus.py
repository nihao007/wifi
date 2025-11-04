# opus_converter.py

import wave
import opuslib
import numpy as np
import os
import logging

# 配置日志
logging.basicConfig(level=logging.INFO, format='%(asctime)s - %(levelname)s - %(message)s')
logger = logging.getLogger(__name__)

class OpusToWavWriter:
    def __init__(self, wav_path, sample_rate=16000, channels=1, sample_width=2):
        self.wav_file = wave.open(wav_path, 'wb')
        self.wav_file.setnchannels(channels)
        self.wav_file.setsampwidth(sample_width)
        self.wav_file.setframerate(sample_rate)
        self.decoder = opuslib.Decoder(sample_rate, channels)

    def write_opus(self, opus_bytes):
        # 动态计算实际帧大小 (单位：采样点数)
        actual_frame_size = 640  # 默认 40ms @ 16kHz
        if len(opus_bytes) == 80:
            actual_frame_size = 640
        elif len(opus_bytes) == 40:
            actual_frame_size = 320
        else:
            # 默认使用 640 采样点（40ms）
            actual_frame_size = 640
            logger.debug(f"未知Opus帧长度: {len(opus_bytes)} 字节，使用默认帧大小 {actual_frame_size} 采样点")

        # 解码
        decoded = self.decoder.decode(opus_bytes, actual_frame_size)
        self.wav_file.writeframes(decoded)

    def close(self):
        self.wav_file.close()


def encode_wav_to_opus(input_wav, frame_duration_ms=40):
    """内部函数：将WAV文件编码为Opus帧列表"""
    wav_file = wave.open(input_wav, 'rb')
    channels = wav_file.getnchannels()
    sample_rate = wav_file.getframerate()
    sample_width = wav_file.getsampwidth()

    if sample_rate != 16000:
        raise ValueError(f"仅支持采样率为16000Hz的WAV文件，当前为 {sample_rate}Hz")
    if channels != 1:
        raise ValueError(f"仅支持单声道WAV文件，当前为 {channels} 声道")
    if sample_width != 2:
        raise ValueError(f"仅支持16位PCM格式的WAV文件，当前位深为 {sample_width * 8} 位")

    frame_size = int(sample_rate * frame_duration_ms / 1000)
    logger.debug(f"Opus编码参数: 采样率: {sample_rate} Hz, 声道数: {channels}, 帧长: {frame_size} 采样点")

    # 创建编码器并配置参数
    encoder = opuslib.Encoder(sample_rate, channels, opuslib.APPLICATION_VOIP)
    encoder.bitrate = 16000
    encoder.complexity = 4
    # encoder.vbr = 1             # 启用VBR
    # encoder.vbr_constraint = 0  # VBR约束关闭
    encoder.vbr = 0               # CBR模式
    encoder.vbr_constraint = 1
    encoder.force_channels = 1
    encoder.bandwidth = opuslib.BANDWIDTH_WIDEBAND

    opus_frames = []
    while True:
        pcm_data = wav_file.readframes(frame_size)
        if not pcm_data:
            break
        if len(pcm_data) < frame_size * sample_width:
            logger.debug("警告：最后一帧数据不足，已补零")
            pcm_data = pcm_data.ljust(frame_size * sample_width, b'\0')

        samples = np.frombuffer(pcm_data, dtype=np.int16)
        encoded = encoder.encode(samples.tobytes(), frame_size)
        opus_frames.append(encoded)

    wav_file.close()
    return opus_frames


def save_opus_file(opus_frames, output_path):
    """保存Opus帧为自定义二进制格式：每帧前1字节表示长度"""
    with open(output_path, 'wb') as f:
        for i, frame in enumerate(opus_frames):
            frame_len = len(frame)
            if frame_len > 255:
                raise ValueError(f"第 {i} 帧长度 {frame_len} 超过255字节限制")
            # f.write(bytes([frame_len]))
            f.write(frame)


def load_opus_file(input_opus):
    """从自定义Opus文件读取所有帧"""
    frames = []
    with open(input_opus, 'rb') as f:
        index = 0
        while True:
            len_byte = f.read(1)
            if not len_byte:
                break
            frame_len = len_byte[0]
            opus_data = f.read(frame_len)
            if len(opus_data) != frame_len:
                logger.debug(f"警告：第 {index} 帧数据不完整，跳过")
                break
            frames.append(opus_data)
            index += 1
    return frames


def wav_to_opus(input_wav: str, output_opus: str, frame_duration_ms: int = 40):
    """
    将WAV文件编码为自定义Opus格式文件
    :param input_wav: 输入WAV文件路径
    :param output_opus: 输出Opus文件路径
    :param frame_duration_ms: 帧长度（毫秒），默认40ms
    """
    if not os.path.exists(input_wav):
        raise FileNotFoundError(f"输入文件不存在: {input_wav}")

    logger.debug(f"开始编码：{input_wav} -> {output_opus}")
    opus_frames = encode_wav_to_opus(input_wav, frame_duration_ms)
    save_opus_file(opus_frames, output_opus)
    logger.debug(f"编码完成，共 {len(opus_frames)} 帧，文件已保存至 {output_opus}")


def opus_to_wav(input_opus: str, output_wav: str, sample_rate=16000, channels=1, sample_width=2):
    """
    将自定义Opus格式文件解码为WAV文件
    :param input_opus: 输入Opus文件路径
    :param output_wav: 输出WAV文件路径
    :param sample_rate: 采样率，默认16000
    :param channels: 声道数，默认1
    :param sample_width: 采样位宽，默认2字节（16bit）
    """
    if not os.path.exists(input_opus):
        raise FileNotFoundError(f"输入文件不存在: {input_opus}")

    logger.debug(f"开始解码：{input_opus} -> {output_wav}")
    writer = OpusToWavWriter(output_wav, sample_rate, channels, sample_width)

    frames = load_opus_file(input_opus)
    for i, frame in enumerate(frames):
        logger.debug(f"解码第 {i} 帧，大小: {len(frame)} 字节")
        writer.write_opus(frame)

    writer.close()
    logger.debug(f"解码完成，文件已保存至 {output_wav}")


if __name__ == "__main__":
    wav_to_opus("input.wav", "output.opus", 40)
    opus_to_wav("output.opus", "decoded.wav")