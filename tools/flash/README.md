# IWO External Flash Tool

PC GUI for programming `asset.bin` into the device external SPI flash over UART.

## What To Flash

Flash **`asset.bin` only** (external flash asset package).

Do **not** flash:

- `iwo_device.bin` / `flashimage.bin` (main MCU firmware)
- raw `.gif` / `opus_*.h` files from `exflash/asset/`

If the wrong file is written to address `0`, the device boots with:

```text
[W] [ASSET] invalid asset header
[W] [APP] Enter exflash programmer mode: asset invalid
```

## Generate `asset.bin`

From the repository root:

```bash
python3 start_build.py merge
```

Output: `project/iwo_device/exflash/asset.bin`

## Run The GUI

### Recommended: from repository root

```bash
python3 start_build.py flash_gui
```

- Working directory is the repo root (same as build/merge).
- Launches `tools/flash/flash_gui.py` with `cwd=tools/flash` so imports are consistent.
- Default asset path resolves to `project/iwo_device/exflash/asset.bin`.

### Direct script

```bash
cd tools/flash
python3 -m pip install -r requirements.txt
python3 flash_gui.py
```

Equivalent if run from `tools/flash`. Running `python3 flash_gui.py` from another directory may still work (paths are based on the script file location), but you must select the correct `asset.bin` manually.

**There is no functional difference in the UART protocol** between the two launch methods. Boot errors after flashing usually mean:

1. Wrong file selected (MCU firmware instead of `asset.bin`).
2. `merge` was not run after asset sources changed.
3. Flash did not finish (disconnected before verify completed).
4. Old/corrupt `asset.bin` on disk.

## Windows Standalone Package

From `tools/flash`:

```bat
package_windows.bat
```

Output folder: `tools/flash/dist/IWO_Flash_Tool/`

Zip that folder and share it. Users run `IWO_Flash_Tool.exe` (no Python install required).

Or with Python installed:

```bat
launch.bat
```

## Settings

Port, baudrate, and last `asset.bin` path are saved under:

- Windows: `%APPDATA%\IWOFlashTool\settings.json`
- Linux/macOS: `~/.config/iwo-flash-tool/settings.json`
