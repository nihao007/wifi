@echo off
setlocal
cd /d "%~dp0"

echo Installing dependencies...
python -m pip install -r requirements.txt pyinstaller -q
if errorlevel 1 (
    echo Failed to install Python packages. Install Python 3 and retry.
    exit /b 1
)

echo Building Windows package...
pyinstaller --noconfirm --clean ^
    --windowed ^
    --name IWO_Flash_Tool ^
    --paths . ^
    --hidden-import serial ^
    --hidden-import serial.tools.list_ports ^
    flash_gui.py

if errorlevel 1 (
    echo PyInstaller build failed.
    exit /b 1
)

copy /Y README.md dist\IWO_Flash_Tool\ >nul 2>&1
echo.
echo Done. Distribute this folder:
echo   %~dp0dist\IWO_Flash_Tool\
echo Zip it and share with other Windows users.
endlocal
