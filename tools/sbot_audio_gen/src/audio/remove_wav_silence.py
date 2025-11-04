import numpy as np
import wave

def remove_wav_silence(input_file, output_file, threshold=0.01):
    """
        功能:
                * 消除 WAV 中静音/安静 部分
        参数:
                * str 输入 WAV 路径 input_file
                * str 处理静音后, 输出 WAV 路径 output_file
                * float 判断静音的阈值 threshold
        返回值:
                * /
    """
    # 打开输入的WAV文件
    with wave.open(input_file, 'rb') as wav_in:
        params = wav_in.getparams()
        frames = wav_in.readframes(wav_in.getnframes())
        audio_data = np.frombuffer(frames, dtype=np.int16)

    # 查找非静音部分
    non_silent_indices = np.where(np.abs(audio_data) > threshold)[0]
    start_index = non_silent_indices[0]
    end_index = non_silent_indices[-1]

    # 提取非静音音频数据
    non_silent_audio = audio_data[start_index:end_index+1]

    # 将非静音音频写入新的WAV文件
    with wave.open(output_file, 'wb') as wav_out:
        wav_out.setparams(params)
        wav_out.writeframes(np.array(non_silent_audio, dtype=np.int16).tobytes())
