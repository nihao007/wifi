# IWO External SPI Flash Serial Protocol

This protocol is used by the PC flash tool to program `project/iwo_device/exflash/asset.bin` into the external SPI flash through the main chip UART.

## Boot Mode

On power up, the firmware reads address `0x000000` of the external SPI flash and validates the asset image header, metadata CRC, and full image CRC.

- If the asset image is valid, the device starts the normal application flow.
- If the asset image is missing or invalid, the device initializes UART1 and enters external flash programming mode.
- Programming mode owns UART1 exclusively; the SmartBot serial protocol is not started.

Default UART settings:

- Baudrate: `1000000`
- Data bits: `8`
- Parity: none
- Stop bits: `1`
- Flow control: none

## Frame Format

All multi-byte integer fields are little endian.

| Field | Size | Description |
| --- | ---: | --- |
| Magic | 2 | Fixed bytes `0x55 0xAA` |
| Cmd | 1 | Command ID |
| Len | 2 | Payload length |
| Payload | Len | Command-specific data |
| CRC16 | 2 | CRC-16/CCITT-FALSE over `Magic + Cmd + Len + Payload`, initial value `0xFFFF` |

Response frames use `Cmd | 0x80`. A status-only response payload is one byte.

## Commands

| Command | ID | Request Payload | Response Payload |
| --- | ---: | --- | --- |
| HELLO | `0x01` | empty | ASCII `IWOFLASH` |
| INFO | `0x02` | empty | `u32 jedec_id`, `u32 asset_magic` |
| BEGIN | `0x03` | `u32 image_size`, `u32 image_crc32` | status |
| ERASE | `0x04` | `u32 addr`, `u32 size` | status |
| WRITE | `0x05` | `u32 addr`, `bytes data` | status |
| VERIFY | `0x06` | empty | status |
| END | `0x07` | empty | status, then device reboot |

The PC should program the image in chunks: for each block, send `ERASE(addr, size)` and then `WRITE(addr, data)` packets for that same range before moving to the next block. A typical block size is 64 KiB. `WRITE` packet data should be no larger than 1020 bytes; the firmware splits data into flash page programs internally.

## Status Codes

| Code | Meaning |
| ---: | --- |
| `0x00` | OK |
| `0x01` | Unknown command |
| `0x02` | Frame CRC error |
| `0x03` | Invalid payload length |
| `0x04` | Flash erase/write error or timeout |
| `0x05` | Verify failed |

## Recommended PC Flow

1. Open serial port and send `HELLO` until `IWOFLASH` is received.
2. Send `INFO` and check that a non-zero JEDEC ID is returned.
3. Parse `asset.bin` and compute CRC32 over the whole file.
4. Send `BEGIN(image_size, image_crc32)`.
5. Repeat until the full image is programmed:
   - `ERASE(addr, chunk_size)`
   - sequential `WRITE(addr, data)` frames for the same `[addr, addr + chunk_size)` range
6. Send `VERIFY`; firmware reads back the programmed range and compares CRC32.
7. Send `END` to reboot the device.

Timeouts should be at least 1000 ms for normal frames. Scale `ERASE` timeout from the current chunk size, not the full image size. `VERIFY` still scales with the full image size, for example:

- per-chunk `ERASE`: about 0.45 s per 4 KB sector, typically under 120 s
- `VERIFY`: at least 90 s, about 20 s per MiB, capped around 600 s

The PC may retry a command up to three times when no response is received or a CRC error is reported.
