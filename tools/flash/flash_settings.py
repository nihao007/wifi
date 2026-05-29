#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import json
import os
import sys
from pathlib import Path


def settings_path() -> Path:
    if sys.platform == "win32":
        base = Path(os.environ.get("APPDATA", Path.home())) / "IWOFlashTool"
    else:
        base = Path.home() / ".config" / "iwo-flash-tool"
    base.mkdir(parents=True, exist_ok=True)
    return base / "settings.json"


def load_settings() -> dict:
    path = settings_path()
    if not path.exists():
        return {}
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except (OSError, json.JSONDecodeError):
        return {}


def save_settings(port: str, baudrate: str, asset_bin: str) -> None:
    payload = {
        "port": port,
        "baudrate": baudrate,
        "asset_bin": asset_bin,
    }
    settings_path().write_text(json.dumps(payload, indent=2), encoding="utf-8")
