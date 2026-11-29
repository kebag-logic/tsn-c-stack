#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turn captured AVTP control frames into seeds for the receive-path harnesses.

Usage: import_pcap.py --out SEEDS_DIR CAPTURE.pcap [CAPTURE.pcap ...]

Reads classic pcap files of Ethernet frames (microsecond or nanosecond, either
byte order) and keeps the AVTP control frames (EtherType 0x22F0). Each frame
loses any 802.1Q tag, since the cores take untagged frames (docs/PORTING.md),
and its MAC addresses: the source becomes the harnesses' peer, and an
individual destination becomes the harnesses' entity. Each distinct frame is
written as a one-record seed (fuzz_record.h) into the directory of every
harness that receives its subtype: ADP to adp and acmp_adp, ACMP to acmp and
MAAP to maap. The PDU bodies keep their entity and stream identifiers, so keep
imported seeds out of the repository. Exits non-zero on an unreadable file.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import sys

PCAP_MAGICS = {
    bytes.fromhex("d4c3b2a1"): "<",
    bytes.fromhex("4d3cb2a1"): "<",
    bytes.fromhex("a1b2c3d4"): ">",
    bytes.fromhex("a1b23c4d"): ">",
}
LINKTYPE_ETHERNET = 1
ETHERTYPE_VLAN = 0x8100
ETHERTYPE_AVTP = 0x22F0
# fuzz_ops.h identities: FUZZ_PEER_MAC and FUZZ_ENTITY_MAC.
PEER_MAC = bytes.fromhex("020000000002")
ENTITY_MAC = bytes.fromhex("020000000001")
# IEEE 1722-2016 Table 6 control subtypes, and the harnesses that read them.
HARNESSES = {0xFA: ("adp", "acmp_adp"), 0xFC: ("acmp",), 0xFE: ("maap",)}
RECORD_RX = 0
RECORD_MAX = 255


def frames(path):
    """Yield each Ethernet frame of a classic pcap file."""
    data = path.read_bytes()
    order = PCAP_MAGICS.get(data[:4])
    if order is None:
        raise SystemExit(f"{path}: not a classic pcap file (pcapng is not read)")
    if struct.unpack(order + "I", data[20:24])[0] != LINKTYPE_ETHERNET:
        raise SystemExit(f"{path}: not an Ethernet capture")
    offset = 24
    while offset + 16 <= len(data):
        captured = struct.unpack(order + "I", data[offset + 8:offset + 12])[0]
        yield data[offset + 16:offset + 16 + captured]
        offset += 16 + captured


def untagged(frame):
    """The frame without its 802.1Q tags, or None if it is too short."""
    while len(frame) >= 18 and struct.unpack(">H", frame[12:14])[0] == ETHERTYPE_VLAN:
        frame = frame[:12] + frame[16:]
    return frame if len(frame) >= 15 else None


def neutral_addresses(frame):
    """Replace the source, and an individual destination, with harness MACs."""
    group = frame[0] & 1
    destination = frame[:6] if group else ENTITY_MAC
    return destination + PEER_MAC + frame[12:]


def write_seed(out, harness, frame):
    directory = out / harness
    directory.mkdir(parents=True, exist_ok=True)
    payload = frame[:RECORD_MAX]
    name = "capture-" + hashlib.sha1(payload).hexdigest()[:12]
    (directory / name).write_bytes(bytes([RECORD_RX, len(payload)]) + payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, required=True, help="seed directory, as make_seeds writes")
    parser.add_argument("captures", type=Path, nargs="+")
    args = parser.parse_args()
    seen = set()
    for capture in args.captures:
        for raw in frames(capture):
            frame = untagged(raw)
            if frame is None or struct.unpack(">H", frame[12:14])[0] != ETHERTYPE_AVTP:
                continue
            frame = neutral_addresses(frame)
            if frame[14] not in HARNESSES or frame in seen:
                continue
            seen.add(frame)
            for harness in HARNESSES[frame[14]]:
                write_seed(args.out, harness, frame)
    print(f"import_pcap: {len(seen)} distinct control frames written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
