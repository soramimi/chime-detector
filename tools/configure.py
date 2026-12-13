"""Create a private Pico W firmware copy locally. No third-party packages."""
import argparse
import getpass
import ipaddress
import os
from pathlib import Path
import struct

MARKER = b"CHIME-WIFI-V1".ljust(16, b"\0")
SETTINGS = struct.Struct("!16s33s64s4sH")


def configure(data, ssid, password, group, port):
    ssid, password = ssid.encode(), password.encode()
    if not 1 <= len(ssid) <= 32 or b"\0" in ssid:
        raise ValueError("SSID must be 1-32 bytes")
    if not 8 <= len(password) <= 63 or b"\0" in password:
        raise ValueError("WPA2 passphrase must be 8-63 bytes")
    address = ipaddress.IPv4Address(group).packed
    if address[0] != 239 or not 1 <= port <= 65535:
        raise ValueError("Use a 239.x.x.x group and a port from 1 to 65535")

    offset = data.find(MARKER)
    if (len(data) % 512 or offset % 512 != 32 or data.count(MARKER) != 1
            or data[offset:offset + SETTINGS.size] != MARKER.ljust(SETTINGS.size, b"\0")):
        raise ValueError("Expected a blank chime-detector Pico W UF2")
    for i in range(0, len(data), 512):
        header = struct.unpack_from("<8I", data, i)
        if (header[:3] != (0x0A324655, 0x9E5D5157, 0x2000)
                or header[4:] != (256, i // 512, len(data) // 512, 0xE48BFF56)
                or struct.unpack_from("<I", data, i + 508)[0] != 0x0AB16F30):
            raise ValueError("Invalid RP2040 UF2 block")
    fields = SETTINGS.pack(MARKER, ssid, password, address, port)
    return data[:offset] + fields + data[offset + SETTINGS.size:]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("firmware", type=Path, nargs="?", default=Path("blink.uf2"))
    parser.add_argument("--group", default="239.255.42.99")
    parser.add_argument("--port", type=int, default=5000)
    parser.add_argument("--output", type=Path, default=Path("chime-private.uf2"))
    args = parser.parse_args()
    try:
        data = args.firmware.read_bytes()
        result = configure(data, input("Wi-Fi SSID: "), getpass.getpass("WPA2 password: "),
                           args.group, args.port)
        fd = os.open(args.output, os.O_CREAT | os.O_EXCL | os.O_WRONLY | getattr(os, "O_BINARY", 0), 0o600)
        with os.fdopen(fd, "wb") as stream:
            stream.write(result)
    except (ValueError, OSError) as exc:
        parser.error(str(exc))
    print(f"{args.output} contains your Wi-Fi password. Do not share it.")


if __name__ == "__main__":
    main()
