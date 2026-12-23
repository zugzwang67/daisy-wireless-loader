"""Check an app against firmware/installer/update_slots.h before uploading."""
from pathlib import Path
from struct import unpack_from
import sys

path, name = sys.argv[1:]
image = Path(path).read_bytes()
if not 8 <= len(image) <= 256 * 1024:
    sys.exit("Expected an 8-byte to 256 KiB SRAM image")
stack, entry = unpack_from("<II", image)
base = 0x24000000
if stack != 0x20020000 or not entry & 1 or not base + 8 <= entry < base + len(image):
    sys.exit("Invalid SRAM stack or reset vector")
if f"APP READY {name}\n".encode() not in image:
    sys.exit("Expected UART startup message missing")
print(f"{name}: {len(image):,} bytes, SRAM vectors and startup string OK")
