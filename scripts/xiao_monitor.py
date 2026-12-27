"""Read ESP32-S3 native USB logs on macOS, reconnecting after sleep."""
import argparse
from datetime import datetime
from pathlib import Path
import time

import serial
from serial.tools import list_ports


def log(message):
    print(datetime.now().astimezone().isoformat(timespec="milliseconds"), message, flush=True)


def monitor(port):
    waiting = False
    while True:
        try:
            ports = [p.device for p in list_ports.comports()
                     if (p.vid, p.pid) == (0x303A, 0x1001)
                     and p.device.startswith("/dev/cu.")
                     and (not port or port == p.device)]
            if len(ports) > 1:
                raise SystemExit("Specify one USB port: " + ", ".join(ports))
            if ports:
                with serial.Serial(port=None, baudrate=115200, timeout=1, exclusive=True) as dev:
                    dev.dtr = dev.rts = False
                    dev.port = ports[0]
                    dev.open()
                    log("Connected " + dev.port)
                    waiting = False
                    while True:
                        line = dev.read_until(size=4096)
                        if line:
                            log(line.decode(errors="replace").rstrip("\r\n"))
                        elif not Path(dev.port).exists():
                            log("Disconnected " + dev.port)
                            break
        except (serial.SerialException, OSError) as exc:
            if not waiting:
                log(f"USB unavailable: {exc}")
        if not waiting:
            log("Waiting for ESP USB Serial/JTAG")
            waiting = True
        time.sleep(1)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port", nargs="?", help="optional /dev/cu.usbmodem…")
    try:
        monitor(parser.parse_args().port)
    except KeyboardInterrupt:
        pass
