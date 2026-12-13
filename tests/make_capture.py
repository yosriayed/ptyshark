#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate deterministic Ethernet/IPv4/UDP traffic for scale measurements."""
import argparse
import struct

parser = argparse.ArgumentParser()
parser.add_argument("output")
parser.add_argument("--packets", type=int, required=True)
args = parser.parse_args()
if args.packets < 0:
    parser.error("--packets must be nonnegative")
ethernet = bytes.fromhex("0200000000020200000000010800")
ip = bytearray(struct.pack("!BBHHHBBH4s4s", 0x45, 0, 44, 0, 0, 64, 17, 0,
                           bytes([192, 0, 2, 1]), bytes([192, 0, 2, 2])))
checksum = sum(struct.unpack("!10H", ip))
while checksum >> 16:
    checksum = (checksum & 65535) + (checksum >> 16)
ip[10:12] = struct.pack("!H", (~checksum) & 65535)
with open(args.output, "wb") as stream:
    stream.write(struct.pack("<IHHIIII", 0xa1b2c3d4, 2, 4, 0, 0, 65535, 1))
    for n in range(args.packets):
        udp = struct.pack("!HHHH", 40000, 40001 + n % 2, 24, 0)
        packet = ethernet + ip + udp + struct.pack("!QQ", n, 0)
        stream.write(struct.pack("<IIII", 1700000000 + n // 1000000, n % 1000000, len(packet), len(packet)))
        stream.write(packet)
