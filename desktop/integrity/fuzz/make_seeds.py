#!/usr/bin/env python3
"""Writes a few valid inputs for the fuzz target, so that it starts deep inside the parsers and the file readers.

    make_seeds.py <corpus folder>

The first byte of each input picks what fuzz_integrity.cpp tests, the second is an extra value. The rest is the data.
"""
import os
import struct
import sys


def pe():
    data = bytearray(0x800)
    data[0:2] = b"MZ"
    struct.pack_into("<I", data, 0x3c, 0x80)
    struct.pack_into("<I", data, 0x80, 0x00004550)
    struct.pack_into("<HH", data, 0x84, 0x8664, 2)
    struct.pack_into("<H", data, 0x94, 240)
    optional = 0x98
    struct.pack_into("<H", data, optional, 0x20b)
    struct.pack_into("<Q", data, optional + 24, 0x140000000)
    struct.pack_into("<I", data, optional + 108, 16)
    struct.pack_into("<II", data, optional + 112 + 40, 0x2000, 12)
    table = optional + 240
    data[table:table + 5] = b".text"
    struct.pack_into("<IIII", data, table + 8, 0x100, 0x1000, 0x200, 0x400)
    struct.pack_into("<I", data, table + 36, 0x60000020)
    data[table + 40:table + 46] = b".reloc"
    struct.pack_into("<IIII", data, table + 48, 12, 0x2000, 0x200, 0x600)
    struct.pack_into("<I", data, table + 76, 0x42000040)
    struct.pack_into("<IIH", data, 0x600, 0x1000, 12, 0xa010)
    return bytes(data[:1200])


def elf():
    data = bytearray(0x200)
    data[0:6] = b"\x7fELF\x02\x01"
    struct.pack_into("<Q", data, 32, 64)
    struct.pack_into("<HH", data, 54, 56, 2)
    struct.pack_into("<II", data, 64, 1, 5)
    struct.pack_into("<Q", data, 64 + 8, 0x100)
    struct.pack_into("<Q", data, 64 + 32, 0x80)
    struct.pack_into("<II", data, 120, 1, 6)
    struct.pack_into("<Q", data, 120 + 8, 0x180)
    struct.pack_into("<Q", data, 120 + 32, 0x20)
    return bytes(data)


def image():
    body = bytes(range(100))
    return b"RCIMAGE1" + bytes([5]) + struct.pack("<I", len(body)) + b"other" + body


def parameters():
    # two ranges, three values
    return bytes([2]) + struct.pack("<II", 16, 300) + struct.pack("<II", 1000, 64) + bytes([3, 1, 2, 15])


def text(value):
    data = value.encode()
    return bytes([len(data)]) + data


def hello():
    # version, flags, nonce, session, room, expiry, addresses, signature
    return bytes([1, 1]) + bytes(32) + bytes(16) + text("room-1") + struct.pack("<Q", 1800000000) + bytes([2]) + text("203.0.113.7:4534") + text("198.51.100.9:4534") + bytes(64)


def answer():
    # version, status, release, system, connection, signature, install, install signature
    return bytes([1, 0]) + text("desktop.7") + text("windows-x64") + text("203.0.113.7:4534") + bytes(64) + text("abc") + bytes(64)


def challenge():
    # version, room, session, nonce, expiry, parameters with a two byte length, signature
    body = parameters()
    return bytes([1]) + text("room-1") + bytes(16) + bytes(16) + struct.pack("<Q", 1800000000) + struct.pack("<H", len(body)) + body + bytes(64)


def result():
    # version, nonce, refusal, fault, hash, values
    return bytes([1]) + bytes(16) + bytes([0, 0]) + bytes(32) + bytes([2]) + struct.pack("<ii", 7, -7)


def leb(value):
    out = bytearray()
    while True:
        byte = value & 0x7F
        value >>= 7
        out.append(byte | (0x80 if value else 0))
        if not value:
            return bytes(out)


def wasm():
    # a module as the browser build makes one: a data section with .rodata, and the rc_integrity section
    data = leb(1) + bytes([0, 0x41]) + leb(1024) + bytes([0x0B]) + leb(64) + bytes(range(64))
    custom = leb(12) + b"rc_integrity" + bytes([1]) + struct.pack("<II", 1024, 1024 + 128)
    return b"\0asm\1\0\0\0" + bytes([11]) + leb(len(data)) + data + bytes([0]) + leb(len(custom)) + custom


def browser_answer():
    # a browser's answer: status 2, then a ticket: key, expiry, account, signature
    return bytes([1, 2]) + text("web.7") + text("wasm") + text("wss://host/signal/room-1") + bytes(64) + text("") + bytes(64) + bytes([1]) + bytes(32) + struct.pack("<Q", 1800003600) + text("user-1") + bytes(64)


def main():
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    seeds = {
        "parameters": bytes([0, 0]) + parameters(),
        "challenge": bytes([3, 0]) + challenge(),
        "result": bytes([4, 0]) + result(),
        "pe": bytes([5, 0]) + pe(),
        "elf": bytes([5, 0]) + elf(),
        "image": bytes([5, 1]) + image(),
        "hello": bytes([1, 3]) + hello(),
        "answer": bytes([2, 0]) + answer(),
        "wasm": bytes([5, 0]) + wasm(),
        "browser-answer": bytes([2, 0]) + browser_answer(),
        "result-page": bytes([4, 0]) + result() + bytes([9, 1, 1, 0, 0, 0, 2, 0, 9, 0]),
    }
    for name, data in seeds.items():
        with open(os.path.join(folder, "seed-" + name), "wb") as f:
            f.write(data)


if __name__ == "__main__":
    main()
