#coding: utf-8

import os
import pandas as pd
import logging
from dataclasses import dataclass, field
from typing import Optional, List

# 配置日志
logging.basicConfig(level=logging.INFO, format='%(asctime)s - %(levelname)s - %(message)s')
logger = logging.getLogger(__name__)

@dataclass(kw_only=True)
class AudioConfig:
    """音频配置数据类 - 支持变体ID和项目名"""
    project_name: str = ""
    event_id: int
    audio_format: str
    frame_length: int
    text: str
    generate_audio: bool
    audio_path: Optional[str]
    speaker: str
    volume: int
    speed: int
    variant_id: int = 0

class ExcelParser:
    """Excel配置文件解析器"""

    # 默认值定义
    DEFAULT_AUDIO_FORMAT = "opus"
    DEFAULT_SPEAKER = "moyunxuan_meet"
    DEFAULT_FRAME_LEN = 40
    DEFAULT_VOLUME = 100
    DEFAULT_SPEED = 50

    # 必填列
    REQUIRED_COLUMNS = ['事件ID', '音频文本', '是否生成音频']

    def __init__(self, excel_path: str):
        """
        初始化Excel解析器

        Args:
            excel_path: Excel文件路径
        """
        self.excel_path = excel_path
        self.project_name = "defalut_name"
        self.audio_configs: List[AudioConfig] = []

    def validate_excel_file(self) -> bool:
        """
        验证Excel文件是否存在且格式正确

        Returns:
            bool: 文件是否有效
        """
        if not os.path.exists(self.excel_path):
            logger.error(f"Excel文件不存在: {self.excel_path}")
            return False

        if not self.excel_path.endswith(('.xlsx', '.xls')):
            logger.error(f"文件格式不支持，请使用.xlsx或.xls格式: {self.excel_path}")
            return False

        return True

    def parse_excel_get_project_name(self) -> str:
        """
        解析Excel文件，返回项目名，指定第一行第三列位置
        """
        full_df = pd.read_excel(self.excel_path, sheet_name="Sheet1", header=None)
        logger.info(f"成功读取Excel文件: {self.excel_path}")

        # 获取单元格值
        cell_value = full_df.iloc[0, 2]

        if not pd.isna(cell_value):
            self.project_name = str(cell_value)

        return self.project_name

    def parse_excel_get_audio_config(self) -> List[AudioConfig]:
        """
        解析Excel文件，返回音频配置列表

        Returns:
            List[AudioConfig]: 音频配置对象列表
        """
        if not self.validate_excel_file():
            return []

        try:
            # 读取Excel文件
            df = pd.read_excel(self.excel_path, sheet_name="Sheet1", header=1)
            logger.info(f"成功读取Excel文件: {self.excel_path}")

            # 验证必需列
            missing_columns = [col for col in self.REQUIRED_COLUMNS if col not in df.columns]
            if missing_columns:
                logger.error(f"Excel文件缺少必需列: {missing_columns}")
                return []

            # 处理每一行数据
            for index, row in df.iterrows():
                try:
                    config = self._parse_row(row, index + 2)
                    if config:
                        # 修改相同事件id的变体id，每次增加1
                        max_variant_id = -1
                        for exit_config in self.audio_configs:
                            if exit_config.event_id == config.event_id:
                                if exit_config.variant_id > max_variant_id:
                                    max_variant_id = exit_config.variant_id
                        config.variant_id = max_variant_id + 1

                        self.audio_configs.append(config)
                        logger.info(f"成功解析第{index + 2}行数据: 事件ID={config.event_id}，变体id={config.variant_id}")
                except Exception as e:
                    logger.error(f"解析第{index + 2}行数据时出错: {e}")
                    continue

            logger.info(f"Excel解析完成，共解析{len(self.audio_configs)}条音频配置")
            return self.audio_configs

        except Exception as e:
            logger.error(f"读取Excel文件时出错: {e}")
            return []

    def _parse_row(self, row: pd.Series, row_num: int) -> Optional[AudioConfig]:
        """
        解析单行数据

        Args:
            row: Excel行数据
            row_num: 行号(用于错误提示)

        Returns:
            AudioConfig: 音频配置对象，解析失败返回None
        """
        try:
            # 解析事件ID
            event_id = int(row['事件ID'])
            if event_id <= 0:
                logger.error(f"第{row_num}行: 事件ID必须为正整数")
                return None

            # 解析音频格式
            audio_format = str(row.get('音频格式', self.DEFAULT_AUDIO_FORMAT))
            if pd.isna(audio_format) or audio_format.strip() == "":
                audio_format = self.DEFAULT_AUDIO_FORMAT

            # 解析音频帧长
            frame_length = int(row.get('音频帧长', self.DEFAULT_FRAME_LEN))
            if frame_length <= 0:
                logger.error(f"第{row_num}行: 音频帧长必须为正整数")
                return None

            # 解析音频文本
            text = str(row['音频文本'])
            if pd.isna(text) or text.strip() == "":
                logger.error(f"第{row_num}行: 音频文本不能为空")
                return None

            # 解析是否生成音频
            generate_flag = str(row['是否生成音频']).strip().lower()
            if generate_flag in ['是', 'yes', 'true', '1', 'y']:
                generate_audio = True
            elif generate_flag in ['否', 'no', 'false', '0', 'n']:
                generate_audio = False
            else:
                logger.error(f"第{row_num}行: 是否生成音频必须为'是'或'否'")
                return None

            # 解析音频路径
            audio_path = None
            if not generate_audio:
                audio_path = str(row.get('音频路径', ''))
                if pd.isna(audio_path) or audio_path.strip() == "":
                    logger.error(f"第{row_num}行: 当不生成音频时，必须指定音频路径")
                    return None

                # 验证音频路径是否存在
                if not os.path.exists(audio_path):
                    logger.warning(f"第{row_num}行: 指定的音频路径不存在: {audio_path}")

            # 解析说话人
            speaker = str(row.get('说话人', self.DEFAULT_SPEAKER))
            if pd.isna(speaker) or speaker.strip() == "":
                speaker = self.DEFAULT_SPEAKER

            # 解析音量
            volume = int(row.get('音量', self.DEFAULT_VOLUME))
            if pd.isna(volume):
                volume = self.DEFAULT_VOLUME
            volume = max(0, min(100, volume))  # 限制在0-100范围内

            # 解析语速
            speed = int(row.get('语速', self.DEFAULT_SPEED))
            if pd.isna(speed):
                speed = self.DEFAULT_SPEED
            speed = max(0, min(100, speed))  # 限制在0-100范围内

            # # 解析变体ID（新增字段）
            # variant_id = int(row.get('变体ID', 0))
            # if pd.isna(variant_id):
            #     variant_id = 0
            # variant_id = max(0, min(255, variant_id))  # 限制在0-255范围内

            return AudioConfig(
                event_id=event_id,
                audio_format=audio_format,
                frame_length=frame_length,
                text=text,
                generate_audio=generate_audio,
                audio_path=audio_path,
                speaker=speaker,
                volume=volume,
                speed=speed,
                # variant_id=variant_id,
            )

        except ValueError as e:
            logger.error(f"第{row_num}行: 数据格式错误: {e}")
            return None
        except Exception as e:
            logger.error(f"第{row_num}行: 解析失败: {e}")
            return None

    def get_audio_configs(self) -> List[AudioConfig]:
        """
        获取解析后的音频配置列表

        Returns:
            List[AudioConfig]: 音频配置列表
        """
        return self.audio_configs

    def validate_configs(self) -> bool:
        """
        验证所有音频配置的有效性

        Returns:
            bool: 配置是否全部有效
        """
        if not self.audio_configs:
            logger.error("没有可用的音频配置")
            return False

        # 检查重复的事件ID和变体ID组合
        event_variant_pairs = [(config.event_id, config.variant_id) for config in self.audio_configs]
        duplicate_pairs = set([x for x in event_variant_pairs if event_variant_pairs.count(x) > 1])
        if duplicate_pairs:
            logger.error(f"发现重复的事件ID和变体ID组合: {duplicate_pairs}")
            return False

        logger.info(f"音频配置验证通过，共{len(self.audio_configs)}条配置")
        return True


def main():
    """测试函数"""
    # 创建测试Excel文件
    test_excel = "test_audio_config.xlsx"

    # 测试数据
    test_data = {
        '事件ID': [1001, 1002, 1003],
        '音频格式': ['opus', '', 'pcm'],
        '音频帧长': [20, 20, 30],
        '音频文本': ['欢迎使用系统', '错误提示音', '系统启动完成'],
        '是否生成音频': ['是', '否', '是'],
        '音频路径': ['', './audio/error.wav', ''],
        '说话人': ['moyunxuan_meet', '', 'mercury_yunxi'],
        '音量': [80, 70, 90],
        '语速': [50, 60, 40]
    }

    # 创建测试Excel文件
    df = pd.DataFrame(test_data)
    df.to_excel(test_excel, index=False)
    print(f"创建测试Excel文件: {test_excel}")

    # 测试解析
    parser = ExcelParser(test_excel)
    configs = parser.parse_excel()

    if parser.validate_configs():
        print(f"成功解析{len(configs)}条配置:")
        for config in configs:
            print(f"  事件ID: {config.event_id}, 生成音频: {config.generate_audio}, 文本: {config.text}")

    # 清理测试文件
    if os.path.exists(test_excel):
        os.remove(test_excel)


if __name__ == "__main__":
    main()