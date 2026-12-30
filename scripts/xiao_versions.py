"""Read ESP-IDF app descriptors for the XIAO burn preview."""
import json
import struct
import sys
import zlib
from pathlib import Path


def version(header):
    # Image header (24), segment header (8), then esp_app_desc_t.
    if len(header) < 80 or header[0] != 0xE9 or header[32:36] != b"2T\xcd\xab":
        raise ValueError("無效的 ESP-IDF 韌體標頭")
    value = header[48:80].split(b"\0")[0].decode("ascii")
    if not value or not value.isprintable():
        raise ValueError("無效的版本號")
    return value


def current_version(read):
    parts = {}
    for magic, kind, subtype, offset in struct.iter_unpack("<HBBI24x", read(0x8000, 4096)):
        if magic != 0x50AA:
            break
        parts[kind, subtype] = offset
    slots = [parts[0, i] for i in range(16, 32) if (0, i) in parts]
    if not slots or (1, 0) not in parts or (0, 0) in parts:
        raise ValueError("無法辨識 XIAO OTA 分割表")
    # ESP-IDF stores redundant selection records one sector apart.
    latest = 1
    for sector in (0, 4096):
        record = read(parts[1, 0] + sector, 32)
        seq, state, crc = struct.unpack("<I20xII", record)
        if seq != 0xFFFFFFFF and state not in (3, 4) and crc == zlib.crc32(record[:4], 0xFFFFFFFF):
            latest = max(latest, seq)
    return version(read(slots[(latest - 1) % len(slots)], 80))


def preview(port):
    import esptool

    app = json.loads(Path("flasher_args.json").read_text())["app"]["file"]
    with open(app, "rb") as image:
        target = version(image.read(80))
    with esptool.detect_chip(port) as chip:
        try:
            if chip.CHIP_NAME != "ESP32-S3":
                raise ValueError("裝置不是 ESP32-S3")
            stub = esptool.run_stub(chip)
            esptool.attach_flash(stub)
            try:
                current = current_version(stub.read_flash)
            except ValueError as error:
                current = f"未知（{error}）"
        finally:
            esptool.reset_chip(chip)
    print(f"Current firmware version: {current}")
    print(f"Firmware version to flash: {target}")


if __name__ == "__main__":
    import esptool

    try:
        preview(sys.argv[1])
    except (OSError, ValueError, esptool.FatalError) as error:
        sys.exit(f"無法讀取韌體版本，請確認建置檔及序列埠是否可用。\n{error}")
