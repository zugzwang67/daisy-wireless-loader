#!/usr/bin/env python3
"""Stage or install a Daisy BOOT_SRAM image over the XIAO bench UART bridge."""

import argparse
from pathlib import Path
import struct
import time
import zlib

import serial


CHUNK_SIZE = 128
MAX_IMAGE_SIZE = 256 * 1024
RECEIVER_ERRORS = {
    b"C": "image CRC mismatch",
    b"L": "invalid image size",
    b"M": "invalid header magic",
    b"Q": "QSPI write or verification failed, or the slot area is occupied",
    b"T": "UART receive timed out",
    b"V": "image does not have the expected BOOT_SRAM entry vectors",
}


def wait_for_line(port, expected, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = port.readline().strip()
        if line.startswith(expected):
            return line.decode("ascii")
        if line and b"FAIL" in line:
            raise RuntimeError(line.decode("ascii", errors="replace"))
    raise RuntimeError(f"Timed out waiting for {expected.decode('ascii')}")


def read_exact(port, length, context, timeout=2):
    data = bytearray()
    deadline = time.monotonic() + timeout
    while len(data) < length and time.monotonic() < deadline:
        data.extend(port.read(length - len(data)))
    if len(data) != length:
        raise RuntimeError(f"{context}: received {len(data)} of {length} bytes")
    return bytes(data)


def need_status(actual, expected, context):
    if actual != expected:
        detail = RECEIVER_ERRORS.get(actual, f"unexpected status {actual!r}")
        raise RuntimeError(f"{context}: {detail}")


def wait_for_boot(port, expected_app, expected_rollback):
    deadline = time.monotonic() + 12
    application = None
    rollback = False
    while time.monotonic() < deadline:
        line = port.readline().strip()
        if not line:
            continue
        if line == b"BRIDGE CLOSED":
            break
        print(line.decode("ascii", errors="replace"), flush=True)
        if line.startswith(b"APP READY "):
            application = line[len(b"APP READY "):].decode("ascii")
        if line.startswith(b"APP TIMEOUT:"):
            rollback = True
        if b"FAIL" in line:
            raise RuntimeError("Daisy startup failed")
    else:
        raise RuntimeError("Timed out waiting for the bridge to close")
    if expected_app is not None and application != expected_app:
        raise RuntimeError(f"Expected {expected_app!r} to boot, got {application!r}")
    if rollback != expected_rollback:
        raise RuntimeError("Unexpected recovery result")


def transfer(port, image, args):
    expected_crc = zlib.crc32(image)
    payload = image
    if args.corrupt:
        payload = bytes([image[0] ^ 1]) + image[1:]

    port.write(b"f")
    wait_for_line(port, b"RX_READY_V2", timeout=3)
    print("Daisy entered the receiver with D12 LOW at startup.", flush=True)

    started = time.monotonic()
    port.write(struct.pack("<4sII", b"T3K2", len(payload), expected_crc))
    need_status(read_exact(port, 1, "Header"), b"A", "Header")
    for offset in range(0, len(payload), CHUNK_SIZE):
        chunk = payload[offset:offset + CHUNK_SIZE]
        port.write(chunk)
        context = f"Chunk at byte {offset}"
        need_status(read_exact(port, 1, context), b"A", context)

    status = read_exact(port, 1, "Transfer result")
    need_status(status, b"C" if args.corrupt else b"K", "Transfer result")
    received_size, actual_crc = struct.unpack("<II", read_exact(port, 8, "Size and CRC"))
    if received_size != len(payload) or actual_crc != zlib.crc32(payload):
        raise RuntimeError(f"Daisy reported {received_size:,} bytes, CRC-32 {actual_crc:08X}")
    elapsed = time.monotonic() - started

    if args.corrupt:
        print(f"Daisy rejected the altered image. Expected CRC-32 {expected_crc:08X}, "
              f"received {actual_crc:08X}.")
    else:
        for offset in range(0, len(image), CHUNK_SIZE):
            chunk = image[offset:offset + CHUNK_SIZE]
            port.write(b"R")
            if read_exact(port, len(chunk), f"Readback at byte {offset}") != chunk:
                raise RuntimeError(f"Readback differs in chunk at byte {offset}")
        print(f"Staged {received_size:,} bytes in {elapsed:.2f} s (CRC-32 {actual_crc:08X}).")
        print("Readback matched the original file byte for byte.")
        if args.install or args.interrupt:
            port.write(b"W")
            slot = read_exact(port, 1, "Flash write", timeout=7)
            if slot not in (b"A", b"B"):
                need_status(slot, b"A", "Flash write")
            print(f"Daisy wrote and verified flash slot {slot.decode('ascii')}.", flush=True)
            if args.interrupt:
                print("Withholding commit so the XIAO resets Daisy with an uncommitted slot.",
                      flush=True)
            else:
                port.write(b"Y")
                need_status(read_exact(port, 1, "Commit"), b"P", "Commit")
                print("Committed the image for a trial boot.", flush=True)

    wait_for_boot(port, args.expect_app, args.expect_rollback)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="Daisy firmware .bin file")
    parser.add_argument("--port", required=True, help="XIAO USB serial port")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--install", action="store_true", help="write flash and try booting the image")
    mode.add_argument("--interrupt", action="store_true",
                      help="test recovery by resetting after the flash write and before commit")
    mode.add_argument("--corrupt", action="store_true",
                      help="flip one image bit and check that Daisy rejects it")
    parser.add_argument("--expect-app", help="assert the label of the app that reports ready")
    parser.add_argument("--expect-rollback", action="store_true",
                        help="assert that the XIAO had to reset after a failed trial boot")
    args = parser.parse_args()
    try:
        with args.image.open("rb") as firmware:
            image = firmware.read(MAX_IMAGE_SIZE + 1)
        if not 1 <= len(image) <= MAX_IMAGE_SIZE:
            parser.error(f"image size must be 1–{MAX_IMAGE_SIZE:,} bytes")
        with serial.Serial(args.port, 115200, timeout=0.05, write_timeout=1,
                           exclusive=True) as port:
            port.rts = False
            time.sleep(0.2)
            port.reset_input_buffer()
            transfer(port, image, args)
    except (OSError, RuntimeError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
