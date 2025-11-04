#coding: utf-8

import struct
import os
import logging
from typing import List, Dict, Optional, BinaryIO
from dataclasses import dataclass, field
from typing import Optional
from pathlib import Path
from .excel_parser import AudioConfig

# 配置日志
logging.basicConfig(level=logging.INFO, format='%(asctime)s - %(levelname)s - %(message)s')
logger = logging.getLogger(__name__)

# SADB二进制格式常量
SADB_MAGIC = b"SADB"
SADB_VERSION = 1

# 音频格式映射 - 按照文档定义
AUDIO_FORMAT_MAP = {
    'pcm': 0,
    'speex': 1,
    'opus': 2,
    'mp3': 3
}

@dataclass
class AudioResult:
    """音频处理结果"""
    success: bool
    audio_path: str
    duration: float
    sample_rate: int
    channels: int
    error_message: str = ""
    event_id: int = 0

@dataclass
class BinaryAudioEntry:
    """二进制音频条目 - 支持变体ID"""
    event_id: int
    audio_format: int
    frame_length: int
    audio_data: bytes
    original_path: str
    variant_id: int = 0  # 变体ID，支持一对多

class BinaryGenerator:
    """SADB二进制格式生成器"""

    def __init__(self, output_path: str = "audio_data.bin"):
        """
        初始化二进制生成器

        Args:
            output_path: 输出二进制文件路径
        """
        self.output_path = Path(output_path)
        self.entries: List[BinaryAudioEntry] = []

    def add_audio_entry(self, audio_result: AudioResult, config: AudioConfig) -> bool:
        """
        添加音频条目

        Args:
            audio_result: 音频处理结果
            config: 音频配置

        Returns:
            bool: 添加是否成功
        """
        try:
            if not audio_result.success:
                logger.error("无法添加失败的音频结果: 事件ID {}".format(audio_result.event_id))
                return False

            # 读取音频文件数据
            audio_data = self._read_audio_file(audio_result.audio_path)
            if audio_data is None:
                return False

            # 显示音频文件路径
            logger.debug(f"音频文件路径: {audio_result.audio_path}")

            # 映射音频格式
            audio_format = AUDIO_FORMAT_MAP.get(config.audio_format.lower(), 2)  # 默认opus

            # 创建二进制条目（支持变体ID）
            entry = BinaryAudioEntry(
                event_id=config.event_id,
                audio_format=audio_format,
                frame_length=config.frame_length,
                audio_data=audio_data,
                original_path=audio_result.audio_path,
                variant_id=config.variant_id
            )

            self.entries.append(entry)
            logger.debug("添加音频条目: 事件ID {}, 变体{}, 格式 {}, 大小 {} 字节".format(config.event_id, config.variant_id, config.audio_format, len(audio_data)))
            return True

        except Exception as e:
            logger.error("添加音频条目失败: 事件ID {}, 错误: {}".format(audio_result.event_id, e))
            return False

    def _read_audio_file(self, file_path: str) -> Optional[bytes]:
        """
        读取音频文件数据

        Args:
            file_path: 音频文件路径

        Returns:
            bytes: 音频数据，读取失败返回None
        """
        try:
            if not os.path.exists(file_path):
                logger.error(f"音频文件不存在: {file_path}")
                return None

            with open(file_path, 'rb') as f:
                audio_data = f.read()

            if len(audio_data) == 0:
                logger.error(f"音频文件为空: {file_path}")
                return None

            logger.debug(f"成功读取音频文件: {file_path}, 大小 {len(audio_data)} 字节")
            return audio_data

        except Exception as e:
            logger.error(f"读取音频文件失败: {file_path}, 错误: {e}")
            return None

    def generate_binary_file(self) -> bool:
        """
        生成SADB分离式二进制文件（参考audio_data.c格式）
        """
        if not self.entries:
            logger.error("没有音频条目可生成")
            return False

        try:
            # 按事件ID和变体ID排序，保证条目顺序
            self.entries.sort(key=lambda x: (x.event_id, x.variant_id))

            # 计算头部区和数据区偏移
            header_size = 12
            entry_size = 16
            audio_count = len(self.entries)
            data_offset = header_size + entry_size * audio_count

            # 计算每个条目的数据偏移
            data_offsets = []
            offset = 0
            for entry in self.entries:
                data_offsets.append(offset)
                offset += len(entry.audio_data)

            # 创建输出目录
            self.output_path.parent.mkdir(parents=True, exist_ok=True)

            with open(self.output_path, 'wb') as f:
                # 写入文件头部（12字节）
                # magic[4] + version[2] + audio_count[2] + data_offset[4]
                f.write(struct.pack('<4sHHI', SADB_MAGIC, SADB_VERSION, audio_count, data_offset))

                # 写入所有条目头部（每条16字节）
                for idx, entry in enumerate(self.entries):
                    f.write(struct.pack(
                        '<III4B',
                        entry.event_id,                  # audio_id
                        data_offsets[idx],               # data_offset（相对于数据区）
                        len(entry.audio_data),           # data_size
                        entry.frame_length,              # framesize
                        entry.audio_format,              # format
                        entry.variant_id,                # variant_id
                        0                                # reserved
                    ))

                # 写入所有音频数据
                for entry in self.entries:
                    f.write(entry.audio_data)

            file_size = self.output_path.stat().st_size
            logger.info(f"成功生成分离式二进制文件: {self.output_path}, 大小 {file_size} 字节")
            logger.info(f"包含 {audio_count} 个音频条目")
            return True

        except Exception as e:
            logger.error(f"生成二进制文件失败: {e}")
            return False

    def _write_file_header(self, f: BinaryIO):
        """
        写入文件头 - 新格式 (8字节)

        Args:
            f: 文件对象
        """
        # 新文件头结构 (8字节)
        # magic[4] + version[2] + audio_count[2]
        header_data = struct.pack('<4sHH', SADB_MAGIC, SADB_VERSION, len(self.entries))
        f.write(header_data)

        logger.debug("写入文件头: magic={}, version={}, count={}".format(SADB_MAGIC, SADB_VERSION, len(self.entries)))

    def _write_audio_entry(self, f: BinaryIO, entry: BinaryAudioEntry):
        """
        写入音频条目头 - 新格式 (16字节)

        Args:
            f: 文件对象
            entry: 音频条目
        """
        # 新条目头结构 (16字节)
        # audio_id[4] + data_size[4] + framesize[1] + format[1] + variant_id[1] + reserved[1]
        entry_data = struct.pack(
            '<IIBBBB',
            entry.event_id,
            len(entry.audio_data),
            entry.frame_length,
            entry.audio_format,
            entry.variant_id,
            0  # reserved字段
        )
        f.write(entry_data)

        logger.debug("写入条目头: ID={}, size={}, framesize={}, format={}, variant={}".format(
            entry.event_id, len(entry.audio_data), entry.frame_length, entry.audio_format, entry.variant_id))

    def get_binary_info(self) -> Dict:
        """
        获取二进制文件信息
        """
        if not self.entries:
            return {}

        total_size = sum(len(entry.audio_data) for entry in self.entries)
        formats = {}
        frame_lengths = {}

        for entry in self.entries:
            format_name = next((k for k, v in AUDIO_FORMAT_MAP.items() if v == entry.audio_format), 'unknown')
            formats[format_name] = formats.get(format_name, 0) + 1
            frame_lengths[entry.frame_length] = frame_lengths.get(entry.frame_length, 0) + 1

        return {
            'total_entries': len(self.entries),
            'total_audio_size': total_size,
            'header_size': 12 + (16 * len(self.entries)),  # 文件头 + 所有条目头
            'formats': formats,
            'frame_lengths': frame_lengths,
            'event_id_range': {
                'min': min(entry.event_id for entry in self.entries),
                'max': max(entry.event_id for entry in self.entries)
            }
        }

    def validate_binary_file(self) -> bool:
        """
        验证二进制文件格式
        """
        if not self.output_path.exists():
            logger.error(f"二进制文件不存在: {self.output_path}")
            return False

        try:
            with open(self.output_path, 'rb') as f:
                # 读取文件头（12字节）
                header_data = f.read(12)
                if len(header_data) != 12:
                    logger.error("文件头不完整")
                    return False

                magic, version, audio_count, data_offset = struct.unpack('<4sHHI', header_data)

                if magic != SADB_MAGIC:
                    logger.error(f"魔数不匹配: 期望 {SADB_MAGIC}, 实际 {magic}")
                    return False

                if version != SADB_VERSION:
                    logger.error(f"版本不匹配: 期望 {SADB_VERSION}, 实际 {version}")
                    return False

                if audio_count != len(self.entries):
                    logger.error(f"音频数量不匹配: 期望 {len(self.entries)}, 实际 {audio_count}")
                    return False

                expected_data_offset = 12 + 16 * audio_count
                if data_offset != expected_data_offset:
                    logger.error(f"数据区偏移不匹配: 期望 {expected_data_offset}, 实际 {data_offset}")
                    return False

                # 验证每个条目
                for i, entry in enumerate(self.entries):
                    entry_header_data = f.read(16)
                    if len(entry_header_data) != 16:
                        logger.error(f"条目 {i} 头部不完整")
                        return False

                    audio_id, data_offset_entry, data_size, framesize, format_code, variant_id, reserved = struct.unpack('<III4B', entry_header_data)

                    if audio_id != entry.event_id:
                        logger.error(f"条目 {i} 事件ID不匹配: 期望 {entry.event_id}, 实际 {audio_id}")
                        return False

                    if data_size != len(entry.audio_data):
                        logger.error(f"条目 {i} 数据大小不匹配: 期望 {len(entry.audio_data)}, 实际 {data_size}")
                        return False

                    if framesize != entry.frame_length:
                        logger.error(f"条目 {i} 帧长不匹配: 期望 {entry.frame_length}, 实际 {framesize}")
                        return False

                    if format_code != entry.audio_format:
                        logger.error(f"条目 {i} 格式不匹配: 期望 {entry.audio_format}, 实际 {format_code}")
                        return False

                    if variant_id != entry.variant_id:
                        logger.error(f"条目 {i} 变体ID不匹配: 期望 {entry.variant_id}, 实际 {variant_id}")
                        return False

                # 验证音频数据区长度
                audio_data_total = sum(len(entry.audio_data) for entry in self.entries)
                audio_data_bin = f.read()
                if len(audio_data_bin) != audio_data_total:
                    logger.error(f"音频数据区大小不匹配: 期望 {audio_data_total}, 实际 {len(audio_data_bin)}")
                    return False

                logger.info("二进制文件验证通过")
                return True

        except Exception as e:
            logger.error(f"验证二进制文件失败: {e}")
            return False

    def clear_entries(self):
        """清空条目"""
        self.entries.clear()
        logger.info("清空音频条目")


def main():
    """测试函数"""
    # 创建测试数据
    test_entries = [
        BinaryAudioEntry(
            event_id=1001,
            audio_format=1,  # opus
            frame_length=20,
            audio_data=b"test_audio_data_1",
            original_path="test1.wav"
        ),
        BinaryAudioEntry(
            event_id=1002,
            audio_format=2,  # pcm
            frame_length=30,
            audio_data=b"test_audio_data_2",
            original_path="test2.wav"
        )
    ]

    # 测试二进制生成
    generator = BinaryGenerator("test_audio_data.bin")
    generator.entries = test_entries

    if generator.generate_binary_file():
        info = generator.get_binary_info()
        print(f"二进制文件信息: {info}")

        if generator.validate_binary_file():
            print("二进制文件验证通过")
        else:
            print("二进制文件验证失败")

    # 清理测试文件
    test_bin = Path("test_audio_data.bin")
    if test_bin.exists():
        test_bin.unlink()


if __name__ == "__main__":
    main()