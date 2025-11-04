import numpy as np
import binascii
import wave
import soundfile as sf

def __hex_to_dec(input_hex):
    """
        功能:   十六进制字符串转换为十进制整数
        参数:   input_hex: 输入的十六进制字符串
        返回值: 十进制字符串
    """
    input_hex = input_hex.replace("0x", "")
    input_hex = input_hex.replace("0X", "")
    input_hex = input_hex.split(" ")
    input_hex = input_hex[::-1]
    input_hex = "".join(input_hex)
    return int(input_hex, base=16)


def getWavInfor(input_wav):
    """
        功能:
                * 读取头文件，并根据协议翻译出头信息内容
        参数:
                * str wav文件路径 input_wav
        返回值:
                * dict 头信息内容字典 output_head_infor_dict
    """
    data_type_size_dict = {8:1, 16:2, 24:3, 32:4}
    output_head_infor_dict = {}
    with open(input_wav, "rb") as f:
        data = f.read(44)
        hexstr = binascii.b2a_hex(data)
        hexstr = str(hexstr, "utf-8")
    head_infor_interval_dict = {"文件的数据大小":[4, 8], "区块长度": [16, 20],
                        "音频格式(PCM音频数据的值为1)":[20, 22],"Channels":[22, 24],
                        "Framerate":[24, 28], "每秒的数据字节数":[28, 32],"数据快对齐":[32, 34],
                        "SampWidth":[34, 36]}
    hex_data_list = []
    hexstr_list = list(hexstr)
    tmep = ""
    for index in range(len(hexstr_list)):
        tmep = tmep + hexstr_list[index]
        if index%2:
            hex_data_list.append(tmep)
            tmep = ""

    for key in head_infor_interval_dict:
        get_data_list = hex_data_list[head_infor_interval_dict[key][0]:head_infor_interval_dict[key][-1]]
        get_data_str = " ".join(get_data_list)
        output_head_infor_dict[key] = __hex_to_dec(get_data_str)
    output_head_infor_dict["SampWidth"] = data_type_size_dict[output_head_infor_dict["SampWidth"]]
    output_head_infor_dict["FileDuration"] = (output_head_infor_dict["文件的数据大小"] -44)/(output_head_infor_dict["Channels"] * output_head_infor_dict["Framerate"] * output_head_infor_dict["SampWidth"])
    output_head_infor_dict["SampleTime"] = 1/output_head_infor_dict["Framerate"]
    output_head_infor_dict["nFrames"] = output_head_infor_dict["Framerate"] * output_head_infor_dict["FileDuration"]
    return output_head_infor_dict

def getMono(input_wav_path, output_wav_path, get_channel_index=0):
    """
        功能:   从多声道音频文件充提取指定声道数据
                并且生成音音频文件
        参数:   input_wav_path:     输入原始音频文件
                output_wav_path:    输出音频文件
                get_channel_index:  需要获取的声道索引, 以0开始
        返回值: bool True/False
    """
    get_channel_index = int(get_channel_index)
    print("\033[0;36;33m[Audio Preprocess]获取单声道音频, 抽取 %s 声道\033[0m"%get_channel_index)
    try:
        with wave.open(input_wav_path, 'rb') as f:
            inputFileFormat = f.getsampwidth()
            inputFileChannels = f.getnchannels()
            inputFileFramerate = f.getframerate()
            wav_params = f.getparams()
            datawav = f.readframes(wav_params.nframes)
        audioData = np.fromstring(datawav, dtype = np.short)
        #转化位想要的矩阵数组
        audioData.shape = -1, inputFileChannels
        #把矩阵转置，以单声道数据为行
        audioData = audioData.T
        mono_aduioData = audioData[get_channel_index]
        with wave.open(output_wav_path, "wb") as wavfb:
            wavfb.setnchannels(1)
            wavfb.setsampwidth(inputFileFormat)
            wavfb.setframerate(inputFileFramerate)
            wavfb.writeframes(b''.join(mono_aduioData))
        return True
    except:
        return False



def wavNorm(original_file_path, new_file_output_path, norm_num):
    """
        功能:   wav归一化, 把音频振幅最大值拉到(0.0~1.0)
                注意: norm_num 的范围是 (0.0~1.0), 不在此范围会造成幅度截幅/异常
        参数：  original_file_path: 原始路径
                new_file_output_path: 新路径
        返回值: bool True/False
    """
    wav_infor_dict = {}
    if not (float(norm_num) >= 0.0 and float(norm_num) <= 1.0):
        print("\033[0;36;33m[wavNorm]注意: 归一化范围是 (0.0~1.0), 不在此范围会造成幅度截幅/异常\033[0m")
    try:
        wav_infor_dict = getWavInfor(original_file_path)
        if wav_infor_dict['Channels'] > 1:
            getMono(original_file_path, "temp.wav", 1)
            original_file_path = "temp.wav"
        sig = None
        sig, fs = sf.read(original_file_path)
        sig = sig / max(abs(sig)) * float(norm_num)
        sf.write(new_file_output_path, sig, fs)
        # print("\033[0;36;32m[wavNorm]归一化值: %s 归一化文件: [%s] 成功\033[0m"%(str(norm_num), original_file_path))
        return True
    except:
        print("\033[0;36;31m[wavNorm]归一化值: %s 归一化文件: [%s] 失败\033[0m"%(str(norm_num), original_file_path))
        return False



if __name__=="__main__":
    import sys
    wavNorm(sys.argv[1], sys.argv[2], sys.argv[3])

