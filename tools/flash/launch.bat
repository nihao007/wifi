@echo off
setlocal
cd /d "%~dp0"
python -m pip install -r requirements.txt -q
python flash_gui.py
endlocal
