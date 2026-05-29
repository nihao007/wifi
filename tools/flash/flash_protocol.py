#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import binascii
import struct
import time
from pathlib import Path

try:
    import serial
    import serial.tools.list_ports
except ImportError:  # pragma: no cover - handled by GUI/runtime
    serial = None


MAGIC = b"\x55\xAA"
ASSET_MAGIC = 0x000555AA
RESP_FLAG = 0x80
MAX_PAYLOAD = 1024
MAX_WRITE_DATA = MAX_PAYLOAD - 4

CMD_HELLO = 0x01
CMD_INFO = 0x02
CMD_BEGIN = 0x03
CMD_ERASE = 0x04
CMD_WRITE = 0x05
CMD_VERIFY = 0x06
CMD_END = 0x07

STATUS_OK = 0x00

FLASH_SECTOR_SIZE = 4096
FLASH_PROGRAM_CHUNK = 64 * 1024
ERASE_TIMEOUT_MIN = 8.0
ERASE_TIMEOUT_MAX = 120.0
ERASE_SEC_PER_SECTOR = 0.45
VERIFY_TIMEOUT_MIN = 90.0
VERIFY_TIMEOUT_MAX = 600.0
VERIFY_SEC_PER_MIB = 20.0


def calc_erase_timeout(range_size: int) -> float:
    sectors = (range_size + FLASH_SECTOR_SIZE - 1) // FLASH_SECTOR_SIZE
    return min(ERASE_TIMEOUT_MAX, max(ERASE_TIMEOUT_MIN, sectors * ERASE_SEC_PER_SECTOR + 5.0))


def calc_verify_timeout(image_size: int) -> float:
    mib = image_size / (1024 * 1024)
    return min(VERIFY_TIMEOUT_MAX, max(VERIFY_TIMEOUT_MIN, mib * VERIFY_SEC_PER_MIB + 45.0))


class FlashProtocolError(RuntimeError):
    pass


def crc16_ccitt(data: bytes, crc: int = 0xFFFF) -> int:
    for value in data:
        crc ^= value << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def crc32(data: bytes) -> int:
    return binascii.crc32(data) & 0xFFFFFFFF


def pack_frame(cmd: int, payload: bytes = b"") -> bytes:
    if len(payload) > 0xFFFF:
        raise ValueError("payload too large")
    header = MAGIC + bytes([cmd]) + struct.pack("<H", len(payload))
    crc = crc16_ccitt(header + payload)
    return header + payload + struct.pack("<H", crc)


def unpack_frame(frame: bytes) -> tuple[int, bytes]:
    if len(frame) < 7 or frame[:2] != MAGIC:
        raise FlashProtocolError("invalid frame")
    cmd = frame[2]
    length = struct.unpack_from("<H", frame, 3)[0]
    if len(frame) != 5 + length + 2:
        raise FlashProtocolError("frame length mismatch")
    payload = frame[5:5 + length]
    expect = struct.unpack_from("<H", frame, 5 + length)[0]
    actual = crc16_ccitt(frame[:5 + length])
    if expect != actual:
        raise FlashProtocolError("frame crc mismatch")
    return cmd, payload


def list_ports() -> list[str]:
    if serial is None:
        return []
    return [item.device for item in serial.tools.list_ports.comports()]


class FlashClient:
    def __init__(self, port: str, baudrate: int = 1000000, timeout: float = 1.0):
        if serial is None:
            raise FlashProtocolError("pyserial is not installed. Run: python3 -m pip install pyserial")
        self.ser = serial.Serial(port=port, baudrate=baudrate, timeout=timeout, write_timeout=timeout)

    def close(self) -> None:
        self.ser.close()

    def _read_exact(self, size: int, timeout: float) -> bytes:
        deadline = time.time() + timeout
        data = bytearray()
        while len(data) < size and time.time() < deadline:
            chunk = self.ser.read(size - len(data))
            if chunk:
                data.extend(chunk)
        if len(data) != size:
            raise FlashProtocolError("serial timeout")
        return bytes(data)

    def _read_header(self, timeout: float) -> bytes:
        deadline = time.time() + timeout
        while time.time() < deadline:
            first = self.ser.read(1)
            if first != MAGIC[:1]:
                continue
            second = self.ser.read(1)
            if second != MAGIC[1:2]:
                continue
            remain = self._read_exact(3, max(0.05, deadline - time.time()))
            return MAGIC + remain
        raise FlashProtocolError("serial timeout")

    def request(self, cmd: int, payload: bytes = b"", timeout: float = 1.0, retries: int = 3,
                reset_input: bool = True) -> bytes:
        frame = pack_frame(cmd, payload)
        last_error = None
        for _ in range(retries):
            try:
                if reset_input:
                    self.ser.reset_input_buffer()
                self.ser.write(frame)
                self.ser.flush()
                deadline = time.time() + timeout
                while time.time() < deadline:
                    header = self._read_header(max(0.05, deadline - time.time()))
                    length = struct.unpack_from("<H", header, 3)[0]
                    body = self._read_exact(length + 2, max(0.05, deadline - time.time()))
                    resp_cmd, resp_payload = unpack_frame(header + body)
                    if resp_cmd == (cmd | RESP_FLAG):
                        return resp_payload
                    if resp_cmd == RESP_FLAG:
                        continue
                    raise FlashProtocolError(f"unexpected response cmd 0x{resp_cmd:02X}")
                raise FlashProtocolError("serial timeout")
            except Exception as exc:
                last_error = exc
        raise FlashProtocolError(str(last_error))

    @staticmethod
    def _check_status(payload: bytes) -> None:
        if len(payload) != 1 or payload[0] != STATUS_OK:
            status = payload[0] if payload else 0xFF
            raise FlashProtocolError(f"device returned status 0x{status:02X}")

    def hello(self, timeout: float = 15.0) -> None:
        deadline = time.time() + timeout
        last_error = "serial timeout"
        while time.time() < deadline:
            try:
                payload = self.request(CMD_HELLO, timeout=0.5, retries=1)
                if payload == b"IWOFLASH":
                    return
                last_error = "device returned an invalid HELLO response"
            except FlashProtocolError as exc:
                last_error = str(exc)
            time.sleep(0.1)
        raise FlashProtocolError(
            f"{last_error}. Make sure the device is in external flash mode "
            "(hold volume- for more than 3 seconds during power-on, or boot with an invalid/missing asset image)."
        )

    def info(self) -> tuple[int, int]:
        payload = self.request(CMD_INFO, timeout=1.0)
        if len(payload) != 8:
            raise FlashProtocolError("invalid INFO response")
        return struct.unpack("<II", payload)

    def flash_image(self, image_path: Path, progress=None, stage=None) -> None:
        image = image_path.read_bytes()
        image_crc = crc32(image)

        if stage:
            stage("begin")
        self._check_status(self.request(CMD_BEGIN, struct.pack("<II", len(image), image_crc), timeout=2.0))

        if stage:
            stage("program")
        offset = 0
        while offset < len(image):
            chunk_size = min(FLASH_PROGRAM_CHUNK, len(image) - offset)
            erase_timeout = calc_erase_timeout(chunk_size)
            self._check_status(
                self.request(
                    CMD_ERASE,
                    struct.pack("<II", offset, chunk_size),
                    timeout=erase_timeout,
                    retries=2,
                )
            )

            chunk_offset = 0
            while chunk_offset < chunk_size:
                write_size = min(MAX_WRITE_DATA, chunk_size - chunk_offset)
                addr = offset + chunk_offset
                payload = struct.pack("<I", addr) + image[addr:addr + write_size]
                self._check_status(self.request(CMD_WRITE, payload, timeout=2.0))
                chunk_offset += write_size
                if progress:
                    progress(addr + write_size, len(image))
            offset += chunk_size

        verify_timeout = calc_verify_timeout(len(image))
        if stage:
            stage("verify")
        self._check_status(self.request(CMD_VERIFY, timeout=verify_timeout, retries=2))
        if stage:
            stage("verified")
        self._check_status(self.request(CMD_END, timeout=2.0, retries=1))


def parse_asset_summary(image_path: Path) -> dict:
    data = image_path.read_bytes()
    if len(data) < 64:
        raise ValueError("asset image too small")
    magic, version, header_size, total_size, entry_count, entry_offset, data_offset, header_crc, image_crc = struct.unpack_from("<IHHIIIIII", data, 0)
    return {
        "magic": magic,
        "version": version,
        "header_size": header_size,
        "total_size": total_size,
        "entry_count": entry_count,
        "entry_offset": entry_offset,
        "data_offset": data_offset,
        "header_crc": header_crc,
        "image_crc": image_crc,
        "file_size": len(data),
    }


def self_test() -> None:
    frame = pack_frame(CMD_HELLO, b"abc")
    cmd, payload = unpack_frame(frame)
    assert cmd == CMD_HELLO
    assert payload == b"abc"


if __name__ == "__main__":
    self_test()
    print("flash protocol self-test ok")
