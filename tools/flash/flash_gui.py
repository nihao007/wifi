#!/usr/bin/env python3
# -*- coding: utf-8 -*-

from __future__ import annotations

import queue
import threading
import time
import tkinter as tk
from pathlib import Path
from typing import Optional
from tkinter import filedialog, messagebox, ttk

from flash_protocol import (
    ASSET_MAGIC,
    FLASH_PROGRAM_CHUNK,
    FlashClient,
    FlashProtocolError,
    calc_erase_timeout,
    calc_verify_timeout,
    list_ports,
    parse_asset_summary,
    serial,
)
from flash_settings import load_settings, save_settings

WRITE_PROGRESS_MAX = 90.0
VERIFY_PROGRESS = 92.0
VERIFIED_PROGRESS = 98.0


class FlashGui(tk.Tk):
    def __init__(self):
        super().__init__()
        self.title("IWO External Flash Tool")
        self.geometry("760x520")
        self.msg_queue = queue.Queue()
        self.worker = None
        self.client = None

        repo_root = Path(__file__).resolve().parents[2]
        self.default_bin = repo_root / "project" / "iwo_device" / "exflash" / "asset.bin"
        settings = load_settings()

        self.port_var = tk.StringVar(value=settings.get("port", ""))
        self.baud_var = tk.StringVar(value=str(settings.get("baudrate", "1000000")))
        saved_bin = settings.get("asset_bin", "")
        if saved_bin and Path(saved_bin).exists():
            initial_bin = saved_bin
        else:
            initial_bin = str(self.default_bin)
        self.file_var = tk.StringVar(value=initial_bin)
        self.status_var = tk.StringVar(value="Ready")
        self.port_status_var = tk.StringVar(value="Port closed")
        self.progress_var = tk.DoubleVar(value=0.0)

        self.file_var.trace_add("write", self._on_settings_changed)
        self.baud_var.trace_add("write", self._on_settings_changed)

        self._build_ui()
        self._refresh_ports()
        self._update_asset_info()
        self.after(100, self._drain_messages)

    def _build_ui(self):
        frm = ttk.Frame(self, padding=10)
        frm.pack(fill=tk.BOTH, expand=True)

        row = 0
        ttk.Label(frm, text="Serial Port").grid(row=row, column=0, sticky=tk.W)
        self.port_combo = ttk.Combobox(frm, textvariable=self.port_var, width=24)
        self.port_combo.grid(row=row, column=1, sticky=tk.W, padx=6)
        ttk.Button(frm, text="Refresh", command=self._refresh_ports).grid(row=row, column=2, sticky=tk.W)

        ttk.Label(frm, text="Baudrate").grid(row=row, column=3, sticky=tk.W, padx=(20, 0))
        ttk.Entry(frm, textvariable=self.baud_var, width=14).grid(row=row, column=4, sticky=tk.W, padx=6)

        row += 1
        self.open_btn = ttk.Button(frm, text="Open Port", command=self._toggle_port)
        self.open_btn.grid(row=row, column=1, sticky=tk.W, padx=6, pady=(8, 0))
        ttk.Label(frm, textvariable=self.port_status_var).grid(row=row, column=2, columnspan=3, sticky=tk.W, pady=(8, 0))

        row += 1
        ttk.Label(frm, text="Asset Bin").grid(row=row, column=0, sticky=tk.W, pady=(10, 0))
        ttk.Entry(frm, textvariable=self.file_var).grid(row=row, column=1, columnspan=3, sticky=tk.EW, padx=6, pady=(10, 0))
        ttk.Button(frm, text="Browse", command=self._browse_file).grid(row=row, column=4, sticky=tk.W, pady=(10, 0))

        row += 1
        self.info = tk.Text(frm, height=6, wrap=tk.NONE)
        self.info.grid(row=row, column=0, columnspan=5, sticky=tk.EW, pady=(10, 0))
        self.info.configure(state=tk.DISABLED)

        row += 1
        self.progress = ttk.Progressbar(frm, variable=self.progress_var, maximum=100.0)
        self.progress.grid(row=row, column=0, columnspan=5, sticky=tk.EW, pady=(10, 0))

        row += 1
        ttk.Label(frm, textvariable=self.status_var).grid(row=row, column=0, columnspan=4, sticky=tk.W, pady=(8, 0))
        self.flash_btn = ttk.Button(frm, text="Flash External SPI", command=self._start_flash)
        self.flash_btn.grid(row=row, column=4, sticky=tk.E, pady=(8, 0))

        row += 1
        self.log = tk.Text(frm, height=16, wrap=tk.WORD)
        self.log.grid(row=row, column=0, columnspan=5, sticky=tk.NSEW, pady=(10, 0))

        frm.columnconfigure(3, weight=1)
        frm.rowconfigure(row, weight=1)

    def _on_settings_changed(self, *_args) -> None:
        self._persist_settings()
        self._update_asset_info()

    def _persist_settings(self) -> None:
        save_settings(self.port_var.get(), self.baud_var.get(), self.file_var.get())

    def _refresh_ports(self):
        ports = list_ports()
        self.port_combo["values"] = ports
        if ports and not self.port_var.get():
            self.port_var.set(ports[0])
        if serial is None:
            self._log("pyserial is not installed. Run: python3 -m pip install pyserial")

    def _toggle_port(self):
        if self.client:
            self._close_port()
            return

        if not self.port_var.get():
            messagebox.showerror("Serial Port", "Please select a serial port.")
            return

        try:
            self.client = FlashClient(self.port_var.get(), int(self.baud_var.get()))
        except Exception as exc:
            self.client = None
            self.port_status_var.set("Port closed")
            self._log("ERROR: failed to open serial port: " + str(exc))
            messagebox.showerror("Open Serial Port", str(exc))
            return

        self.open_btn.configure(text="Close Port")
        self.port_combo.configure(state=tk.DISABLED)
        self.port_status_var.set(f"Port open: {self.port_var.get()} @ {self.baud_var.get()}")
        self._log(f"Serial port opened: {self.port_var.get()} @ {self.baud_var.get()}")
        self._persist_settings()

    def _close_port(self):
        if self.client:
            try:
                self.client.close()
            except Exception:
                pass
            self.client = None
        self.open_btn.configure(text="Open Port")
        self.port_combo.configure(state=tk.NORMAL)
        self.port_status_var.set("Port closed")
        self._log("Serial port closed")

    def _browse_file(self):
        filename = filedialog.askopenfilename(
            initialdir=str(Path(self.file_var.get()).parent if self.file_var.get() else self.default_bin.parent),
            initialfile=self.default_bin.name,
            filetypes=[("Binary files", "*.bin"), ("All files", "*.*")],
        )
        if filename:
            self.file_var.set(filename)

    def _validate_asset_bin(self, path: Path) -> Optional[dict]:
        try:
            summary = parse_asset_summary(path)
        except Exception as exc:
            messagebox.showerror("Asset Bin", f"Unable to parse asset image:\n{exc}")
            return None
        if summary["magic"] != ASSET_MAGIC:
            messagebox.showerror(
                "Asset Bin",
                "This is not a valid asset.bin.\n\n"
                f"Magic: 0x{summary['magic']:08X} (expected 0x{ASSET_MAGIC:08X})\n\n"
                "Flash asset.bin from 'python3 start_build.py merge', "
                "not MCU firmware (iwo_device.bin / flashimage.bin).",
            )
            return None
        return summary

    def _update_asset_info(self):
        path = Path(self.file_var.get())
        self.info.configure(state=tk.NORMAL)
        self.info.delete("1.0", tk.END)
        try:
            summary = parse_asset_summary(path)
            valid = summary["magic"] == ASSET_MAGIC
            lines = [
                f"File: {path}",
                f"Magic: 0x{summary['magic']:08X} {'(OK)' if valid else '(INVALID - not asset.bin)'}",
                f"Version: {summary['version']}",
                f"Size: {summary['file_size']} bytes",
                f"Assets: {summary['entry_count']}",
                f"Image CRC32: 0x{summary['image_crc']:08X}",
            ]
            self.info.insert(tk.END, "\n".join(lines))
        except Exception as exc:
            self.info.insert(tk.END, f"Unable to parse asset image: {exc}")
        self.info.configure(state=tk.DISABLED)

    def _set_progress(self, percent: float, status: str) -> None:
        self.progress_var.set(max(0.0, min(100.0, percent)))
        self.status_var.set(status)

    def _start_flash(self):
        if self.worker and self.worker.is_alive():
            return
        if not self.client:
            messagebox.showerror("Serial Port", "Please open the serial port first.")
            return
        path = Path(self.file_var.get())
        if not path.exists():
            messagebox.showerror("Asset Bin", f"File does not exist:\n{path}")
            return
        if self._validate_asset_bin(path) is None:
            return

        self._persist_settings()
        self.flash_btn.configure(state=tk.DISABLED)
        self._set_progress(0.0, "Flashing... 0.0%")
        self.worker = threading.Thread(target=self._flash_worker, args=(path,), daemon=True)
        self.worker.start()

    def _flash_worker(self, path: Path):
        start = time.time()
        try:
            self.msg_queue.put(("log", "Handshake... hold volume- during power-on if the asset is already valid."))
            self.client.hello()
            jedec_id, asset_magic = self.client.info()
            self.msg_queue.put(("log", f"Device JEDEC ID: 0x{jedec_id:06X}, asset magic: 0x{asset_magic:08X}"))
            image_size = path.stat().st_size
            self.msg_queue.put(
                (
                    "log",
                    f"Program chunk {FLASH_PROGRAM_CHUNK // 1024} KiB, "
                    f"erase timeout/chunk {calc_erase_timeout(FLASH_PROGRAM_CHUNK):.0f}s, "
                    f"verify {calc_verify_timeout(image_size):.0f}s",
                )
            )

            def progress(done, total):
                percent = done * WRITE_PROGRESS_MAX / total
                speed = done / max(1.0, time.time() - start)
                self.msg_queue.put(
                    (
                        "progress",
                        percent,
                        f"Programming {percent:.1f}% ({done}/{total} bytes, {speed:.0f} B/s)",
                    )
                )

            def stage(name):
                if name == "begin":
                    self.msg_queue.put(("progress", 0.0, "Begin flashing... 0.0%"))
                    self.msg_queue.put(("log", "Begin flashing..."))
                elif name == "program":
                    self.msg_queue.put(("log", "Programming external flash (erase + write per chunk)..."))
                elif name == "verify":
                    self.msg_queue.put(
                        (
                            "progress",
                            VERIFY_PROGRESS,
                            f"Verifying... {VERIFY_PROGRESS:.1f}%",
                        )
                    )
                    self.msg_queue.put(("log", "Verifying written image..."))
                elif name == "verified":
                    self.msg_queue.put(
                        (
                            "progress",
                            VERIFIED_PROGRESS,
                            f"Verify passed. {VERIFIED_PROGRESS:.1f}%",
                        )
                    )
                    self.msg_queue.put(("log", "Verify passed. Image is valid."))

            self.client.flash_image(path, progress=progress, stage=stage)
            self.msg_queue.put(("done", "Flash complete. Device is rebooting."))
        except Exception as exc:
            self.msg_queue.put(("error", str(exc)))

    def _drain_messages(self):
        try:
            while True:
                msg = self.msg_queue.get_nowait()
                kind = msg[0]
                if kind == "log":
                    self._log(msg[1])
                elif kind == "progress":
                    self._set_progress(msg[1], msg[2])
                elif kind == "done":
                    self._set_progress(100.0, "Complete 100.0%")
                    self._log(msg[1])
                    self.flash_btn.configure(state=tk.NORMAL)
                elif kind == "error":
                    self.status_var.set("Failed")
                    self._log("ERROR: " + msg[1])
                    self.flash_btn.configure(state=tk.NORMAL)
                    messagebox.showerror("Flash Failed", msg[1])
        except queue.Empty:
            pass
        self.after(100, self._drain_messages)

    def _log(self, text: str):
        self.log.insert(tk.END, text + "\n")
        self.log.see(tk.END)

    def destroy(self):
        self._persist_settings()
        self._close_port()
        super().destroy()


def main():
    app = FlashGui()
    app.mainloop()


if __name__ == "__main__":
    main()
