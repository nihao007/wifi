#coding: utf-8

import os
import sys
import argparse
import logging
import shutil
from pathlib import Path
from typing import List, Dict
from utils.excel_parser import ExcelParser, AudioConfig
from audio.gen_wav import gen_wav
from audio.wav_norm import wavNorm
from audio.wav_to_opus import wav_to_opus
from audio.remove_wav_silence import remove_wav_silence
from utils.binary_generator import BinaryGenerator, AudioResult, BinaryAudioEntry, AUDIO_FORMAT_MAP

class AudioProcessor:
    """音频处理器"""

    def __init__(self, output_dir):
        """
        初始化音频处理器

        Args:
            output_dir: 输出目录
        """
        self.output_dir = Path(output_dir)
        self.output_dir.mkdir(parents=True, exist_ok=True)
        self.temp_files = []

    def process_audio_configs(self, configs):
        """
        处理音频配置列表

        Args:
            configs: 音频配置列表

        Returns:
            音频处理结果列表
        """
        results = []

        for config in configs:
            try:
                result = self._process_single_config(config)
                results.append(result)
            except Exception as e:
                logger.error("处理配置失败: {}".format(e))
                result = AudioResult(
                    success=False,
                    audio_path="",
                    duration=0.0,
                    sample_rate=0,
                    channels=0,
                    error_message=str(e),
                    event_id=config.event_id if hasattr(config, 'event_id') else 0
                )
                results.append(result)

        return results

    def _process_single_config(self, config: AudioConfig):
        """
        处理单个音频配置

        Args:
            config: 音频配置

        Returns:
            音频处理结果
        """
        # 生成音频文件 - 包含变体ID避免覆盖
        output_path = self.output_dir / "event_{}_{}.wav".format(config.event_id, config.variant_id)

        try:
            # 如果指定了音频路径，直接使用，否则tts生成
            if config.audio_path:
                shutil.copy(config.audio_path, output_path)
            else:
                gen_wav(
                    text=config.text,
                    volume=config.volume,
                    speed=config.speed,
                    speaker=config.speaker,
                    wav_name=str(output_path)
                )

            # 音频归一化 - 包含变体ID
            normalized_path = self.output_dir / "event_{}_{}_step1_norm.wav".format(config.event_id, config.variant_id)
            wavNorm(str(output_path), str(normalized_path), config.volume / 100)

            # 音频去除静音 - 包含变体ID
            remove_silence_path = self.output_dir / "event_{}_{}_step2_no_silence.wav".format(config.event_id, config.variant_id)
            remove_wav_silence(str(normalized_path), str(remove_silence_path))

            end_audio_path = None
            if config.audio_format == "opus":
                opus_path = self.output_dir / "event_{}_{}_step3_.opus".format(config.event_id, config.variant_id)
                wav_to_opus(str(remove_silence_path), str(opus_path))
                end_audio_path = opus_path
                # 清理原始文件
                # if remove_silence_path.exists():
                #     remove_silence_path.unlink()
            elif config.audio_format == "pcm":
                end_audio_path = remove_silence_path
            else:
                logger.error(f"事件 {config.event_id} 指定了不支持的音频格式")


            # 清理原始文件
            # if output_path.exists():
            #     output_path.unlink()
            # if normalized_path.exists():
            #     normalized_path.unlink()

            return AudioResult(
                success=True,
                audio_path=str(end_audio_path),
                duration=0.0,  # 简化处理
                sample_rate=16000,
                channels=1,
                error_message="",
                event_id=config.event_id
            )

        except Exception as e:
            logger.error("生成音频失败: {}".format(e))
            return AudioResult(
                success=False,
                audio_path="",
                duration=0.0,
                sample_rate=0,
                channels=0,
                error_message=str(e),
                event_id=config.event_id
            )

    def get_processing_summary(self, results):
        """
        获取处理摘要

        Args:
            results: 处理结果列表

        Returns:
            处理摘要字典
        """
        success_count = sum(1 for r in results if r.success)
        failed_count = len(results) - success_count

        return {
            'success_count': success_count,
            'failed_count': failed_count,
            'total_count': len(results),
            'success_rate': success_count / len(results) if results else 0
        }

    def cleanup_temp_files(self):
        """清理临时文件"""
        for temp_file in self.temp_files:
            try:
                if Path(temp_file).exists():
                    Path(temp_file).unlink()
            except Exception as e:
                logger.warning("清理临时文件失败: {}".format(e))

# 确保日志目录存在
Path('output/log').mkdir(parents=True, exist_ok=True)

# 配置日志
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(name)s - %(levelname)s - %(message)s',
    handlers=[
        logging.FileHandler('output/log/audio_generator.log', encoding='utf-8'),
        logging.StreamHandler(sys.stdout)
    ]
)
logger = logging.getLogger(__name__)

class AudioGeneratorApp:
    """音频生成应用主类"""

    def __init__(self):
        """初始化应用"""
        self.project_name = None
        self.excel_parser = None
        self.audio_processor = None
        self.binary_generator = None
        self.audio_configs = []
        self.audio_results = []

    def parse_excel_config(self, excel_path: str) -> bool:
        """
        解析Excel配置文件

        Args:
            excel_path: Excel文件路径

        Returns:
            bool: 解析是否成功
        """
        try:
            logger.info("开始解析Excel配置文件: {}".format(excel_path))
            self.excel_parser = ExcelParser(excel_path)
            self.project_name = self.excel_parser.parse_excel_get_project_name()
            self.audio_configs = self.excel_parser.parse_excel_get_audio_config()

            if not self.audio_configs:
                logger.error("Excel解析失败，没有获得有效配置")
                return False

            if not self.excel_parser.validate_configs():
                logger.error("配置验证失败")
                return False

            logger.info("Excel解析成功，共{}条配置".format(len(self.audio_configs)))
            return True

        except Exception as e:
            logger.error("解析Excel配置失败: {}".format(e))
            return False

    def generate_audio_files(self, output_dir: str = "output/wav") -> bool:
        """
        生成音频文件

        Args:
            output_dir: 输出目录

        Returns:
            bool: 生成是否成功
        """
        try:
            logger.info("开始生成音频文件")
            self.audio_processor = AudioProcessor(output_dir)

            # 处理所有音频配置
            self.audio_results = self.audio_processor.process_audio_configs(self.audio_configs)

            # 统计处理结果
            summary = self.audio_processor.get_processing_summary(self.audio_results)
            logger.info("音频处理完成: {}".format(summary))

            # 检查是否有失败的音频
            failed_results = [r for r in self.audio_results if not r.success]
            if failed_results:
                logger.warning("有{}个音频处理失败:".format(len(failed_results)))
                for result in failed_results:
                    logger.warning("  事件ID {}: {}".format(result.event_id, result.error_message))

            # 清理临时文件
            self.audio_processor.cleanup_temp_files()

            return summary['success_count'] > 0

        except Exception as e:
            logger.error("生成音频文件失败: {}".format(e))
            return False

    def generate_binary_file(self, binary_path: str = "output/bin/audio_data.bin") -> bool:
        """
        生成二进制文件

        Args:
            binary_path: 二进制文件路径

        Returns:
            bool: 生成是否成功
        """
        try:
            all_success = True
            logger.info("开始生成二进制文件")
            # 确保输出目录存在
            Path(binary_path).parent.mkdir(parents=True, exist_ok=True)
            self.binary_generator = BinaryGenerator(binary_path)

            # 添加音频条目
            for result, config in zip(self.audio_results, self.audio_configs):
                if result.success:
                    self.binary_generator.add_audio_entry(result, config)

            # 生成二进制文件
            if not self.binary_generator.generate_binary_file():
                logger.error(f"项目 {self.project_name} 二进制文件生成失败")
                all_success = False

            # 验证二进制文件
            if not self.binary_generator.validate_binary_file():
                logger.error(f"项目 {self.project_name} 二进制文件验证失败")
                all_success = False

            # 输出二进制文件信息
            info = self.binary_generator.get_binary_info()
            logger.info(f"项目 {self.project_name} 二进制文件信息: {info}")

            return all_success

        except Exception as e:
            logger.error("生成二进制文件失败: {}".format(e))
            return False

    def generate_binary_data_h(self, binary_path: str, header_path: str) -> bool:
        """
        读取bin文件并生成C数组格式的头文件

        Args:
            binary_path: 输入的二进制文件路径
            header_path: 输出的C头文件路径

        Returns:
            bool: 成功生成返回True，否则返回False
        """
        try:
            bin_path = Path(binary_path)
            if not bin_path.exists():
                logger.error(f"二进制文件不存在: {bin_path}")
                return False

            header_path_obj = Path(header_path)
            # 确保输出目录存在
            header_path_obj.parent.mkdir(parents=True, exist_ok=True)

            # 读取二进制文件内容[1,3](@ref)
            with open(bin_path, 'rb') as f:
                bin_bytes = f.read()

            # 准备写入头文件内容[1,3](@ref)
            header_content = []

            # 添加头文件保护宏和注释
            header_name = header_path_obj.stem.upper()
            header_content.append(f"#ifndef __{header_name}_H__")
            header_content.append(f"#define __{header_name}_H__")
            header_content.append("")
            header_content.append("// 二进制数据数组，自动从bin文件生成")
            header_content.append("")

            # 添加数组定义
            array_name = f"audio_bin_data"
            header_content.append(f"static const unsigned char {array_name}[] = {{")

            # 每行最多16字节[1,3](@ref)
            for i in range(0, len(bin_bytes), 16):
                chunk = bin_bytes[i:i+16]
                hex_str = ", ".join(f"0x{b:02x}" for b in chunk)
                header_content.append(f"    {hex_str},")

            header_content.append("};")
            header_content.append("")

            # 添加文件大小信息[1](@ref)
            header_content.append(f"// 文件大小: {len(bin_bytes)} 字节")
            header_content.append(f"#define {array_name.upper()}_SIZE {len(bin_bytes)}")
            header_content.append("")
            header_content.append("#endif // 头文件保护结束")
            header_content.append("")

            # 写入头文件[1,3](@ref)
            with open(header_path_obj, 'w', encoding='utf-8') as f:
                f.write("\n".join(header_content))

            logger.info(f"成功生成C头文件: {header_path} (数据大小: {len(bin_bytes)} 字节)")
            return True

        except Exception as e:
            logger.error(f"生成C头文件时出错: {e}")
            return False

    def run(self, excel_path: str, output_dir: str = "output/wav",
            binary_path: str = "output/bin/audio_data.bin", header_path: str = "output/include/audio_data.h") -> bool:
        """
        运行完整的生成流程

        Args:
            excel_path: Excel配置文件路径
            output_dir: 音频输出目录
            binary_path: 二进制文件路径
            header_path: 头文件路径

        Returns:
            bool: 运行是否成功
        """
        try:
            logger.info("=" * 60)
            logger.info("SBot音频生成工具启动")
            logger.info("=" * 60)

            # 1. 解析Excel配置
            if not self.parse_excel_config(excel_path):
                logger.error("Excel配置解析失败，程序退出")
                return False

            # 2. 生成音频文件
            if not self.generate_audio_files(output_dir):
                logger.error("音频文件生成失败，程序退出")
                return False

            # 3. 生成二进制文件
            if not self.generate_binary_file(binary_path):
                logger.error("二进制文件生成失败，程序退出")
                return False

            # 4. 生成头文件
            if not self.generate_binary_data_h(binary_path, header_path):
                logger.error("头文件生成失败，程序退出")
                return False

            logger.info("=" * 60)
            logger.info("所有文件生成完成！")
            logger.info("=" * 60)

            # 输出文件清单
            self._print_file_summary(output_dir, binary_path, header_path)

            return True

        except Exception as e:
            logger.error("程序运行失败: {}".format(e))
            return False

    def _print_file_summary(self, output_dir, binary_path, header_path):
        """打印文件生成摘要"""
        logger.info("生成的文件清单:")

        # 音频文件
        output_path = Path(output_dir)
        if output_path.exists():
            audio_files = list(output_path.glob("*.wav"))
            logger.info("  音频文件目录: {}".format(output_path))
            logger.info("  音频文件数量: {}".format(len(audio_files)))

        # 二进制文件
        binary_file = Path(binary_path)
        if binary_file.exists():
            size = binary_file.stat().st_size
            logger.info("  二进制文件: {} ({} 字节)".format(binary_file, size))

        # 头文件
        header_file = Path(header_path)
        if header_file.exists():
            lines = len(header_file.read_text(encoding='utf-8').splitlines())
            logger.info("  头文件: {} ({} 行)".format(header_file, lines))

        # 日志文件
        log_file = Path("output/log/audio_generator.log")
        if log_file.exists():
            size = log_file.stat().st_size
            logger.info("  日志文件: {} ({} 字节)".format(log_file, size))

def main():
    """主函数"""
    parser = argparse.ArgumentParser(description='SBot音频生成工具')
    parser.add_argument('excel', nargs='?', help='Excel配置文件路径')
    parser.add_argument('-o', '--output', default='output/wav', help='音频输出目录 (默认: output/wav)')
    parser.add_argument('-b', '--binary', default='output/bin/audio_data.bin', help='二进制文件路径 (默认: output/bin/audio_data.bin)')
    parser.add_argument('-H', '--header', default='output/include/audio_data.h', help='头文件路径 (默认: output/include/audio_data.h)')
    parser.add_argument('-v', '--verbose', action='store_true', help='详细输出')

    args = parser.parse_args()

    # 设置日志级别
    if args.verbose:
        logging.getLogger().setLevel(logging.DEBUG)

    # 检查Excel文件
    if not args.excel:
        print("错误：请指定Excel配置文件路径")
        print("使用方法: python main.py audio_config.xlsx")
        print("创建示例文件: python main.py -s")
        parser.print_help()
        return

    excel_path = args.excel
    if not os.path.exists(excel_path):
        print("错误：Excel文件不存在: {}".format(excel_path))
        return

    # 运行生成器
    app = AudioGeneratorApp()
    success = app.run(
        excel_path=excel_path,
        output_dir=args.output,
        binary_path=args.binary,
        header_path=args.header
    )

    if success:
        print("\n✅ 音频生成工具执行成功！")
        print("📁 音频文件目录: {}".format(args.output))
        print("🔢 二进制文件: {}".format(args.binary))
        print("📋 头文件: {}".format(args.header))
        print("📝 日志文件: output/log/audio_generator.log")
    else:
        print("\n❌ 音频生成工具执行失败！")
        print("📝 请查看日志文件: output/log/audio_generator.log")
        sys.exit(1)

if __name__ == "__main__":
    main()