#!/bin/bash

# SBot音频生成工具启动脚本

# 获取脚本所在目录
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" &>/dev/null && pwd)"

# 进入项目目录
cd "$SCRIPT_DIR"

# 检查是否已创建虚拟环境
if [ ! -d ".venv" ]; then
    echo "创建虚拟环境..."
    python3 -m venv .venv
    source .venv/bin/activate
    echo "安装依赖..."
    pip install -r requirements.txt
else
    source .venv/bin/activate
fi

# 检查是否有Excel配置文件
if [ ! -f "config.xlsx" ]; then
    echo "默认配置文件 config.xlsx 不存在，退出运行"
    exit 1
fi

# 运行SBot音频生成工具
echo "启动SBot音频生成工具..."
if [ -f "$1" ]; then
    echo "使用配置文件: $1"
    python src/main.py "$1"
else
    echo "使用默认配置文件: config.xlsx"
    echo "使用方法: $0 [excel文件路径]"
    python src/main.py config.xlsx
fi
