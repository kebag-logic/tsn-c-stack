#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turn captured AVTP control frames into seeds for the receive-path harnesses.

Usage: import_pcap.py --out SEEDS_DIR CAPTURE.pcap [CAPTURE.pcap ...]
       import_pcap.py --self-test

Reads classic pcap files of Ethernet frames (microsecond or nanosecond, either
byte order) and keeps the AVTP control frames (EtherType 0x22F0). Each frame
loses every IEEE 802.1Q C-tag (0x8100) or S-tag (0x88A8), stacked or not,
since the cores take untagged frames (docs/PORTING.md), and its MAC
addresses: the source becomes the harnesses' peer, and an individual
destination becomes the harnesses' entity. Each distinct frame is written as a
one-record seed (fuzz_record.h) into the directory of every harness that
receives its subtype: ADP to adp and acmp_adp, ACMP to acmp and MAAP to maap.
A record that runs past the end of its file is reported and skipped. The PDU
bodies keep their entity and stream identifiers, so keep imported seeds out of
the repository. Exits non-zero, naming the file, for a file that is not a
classic Ethernet pcap file.
--self-test imports synthetic captures and checks every rule above.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import sys
import tempfile

PCAP_MAGICS = {
    bytes.fromhex("d4c3b2a1"): "<",
    bytes.fromhex("4d3cb2a1"): "<",
    bytes.fromhex("a1b2c3d4"): ">",
    bytes.fromhex("a1b23c4d"): ">",
}
PCAP_HEADER = 24
RECORD_HEADER = 16
LINKTYPE_ETHERNET = 1
# IEEE 802.1Q C-VLAN and S-VLAN tag protocol identifiers.
VLAN_TAGS = {0x8100, 0x88A8}
ETHERTYPE_AVTP = 0x22F0
# fuzz_ops.h identities: FUZZ_PEER_MAC and FUZZ_ENTITY_MAC.
PEER_MAC = bytes.fromhex("020000000002")
ENTITY_MAC = bytes.fromhex("020000000001")
# IEEE 1722-2016 Table 6 control subtypes, and the harnesses that read them.
HARNESSES = {0xFA: ("adp", "acmp_adp"), 0xFC: ("acmp",), 0xFE: ("maap",)}
RECORD_RX = 0
RECORD_MAX = 255


class CaptureError(Exception):
    """A file that this importer cannot read as a classic Ethernet capture."""


def frames(path):
    """Yield each Ethernet frame of a classic pcap file."""
    data = path.read_bytes()
    if len(data) < PCAP_HEADER:
        raise CaptureError(f"{path}: shorter than a pcap file header")
    order = PCAP_MAGICS.get(data[:4])
    if order is None:
        raise CaptureError(f"{path}: not a classic pcap file (pcapng is not read)")
    if struct.unpack(order + "I", data[20:24])[0] != LINKTYPE_ETHERNET:
        raise CaptureError(f"{path}: not an Ethernet capture")
    offset = PCAP_HEADER
    while offset < len(data):
        if offset + RECORD_HEADER > len(data):
            print(f"{path}: record header at octet {offset} is truncated; skipped", file=sys.stderr)
            return
        captured = struct.unpack(order + "I", data[offset + 8:offset + 12])[0]
        start = offset + RECORD_HEADER
        if start + captured > len(data):
            print(f"{path}: frame at octet {offset} is truncated; skipped", file=sys.stderr)
            return
        yield data[start:start + captured]
        offset = start + captured


def untagged(frame):
    """The frame without its 802.1Q tags, or None if it is too short."""
    while len(frame) >= 18 and struct.unpack(">H", frame[12:14])[0] in VLAN_TAGS:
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


def import_captures(out, captures):
    """Write the seeds of every capture; return the number of distinct frames."""
    seen = set()
    for capture in captures:
        for raw in frames(capture):
            frame = untagged(raw)
            if frame is None or struct.unpack(">H", frame[12:14])[0] != ETHERTYPE_AVTP:
                continue
            frame = neutral_addresses(frame)
            if frame[14] not in HARNESSES or frame in seen:
                continue
            seen.add(frame)
            for harness in HARNESSES[frame[14]]:
                write_seed(out, harness, frame)
    return len(seen)


# ---- self-test ------------------------------------------------------------

def synthetic_frame(subtype, tags=()):
    out = bytes.fromhex("91e0f0010000") + bytes.fromhex("0a0000000009")
    for tpid in tags:
        out += struct.pack(">HH", tpid, 2)
    return out + struct.pack(">H", ETHERTYPE_AVTP) + bytes([subtype]) + bytes(67)


def synthetic_capture(frames_in, order="<", truncate_last=0):
    out = struct.pack(order + "IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, LINKTYPE_ETHERNET)
    for i, frame in enumerate(frames_in):
        body = frame[:len(frame) - truncate_last] if i == len(frames_in) - 1 else frame
        out += struct.pack(order + "IIII", 0, 0, len(frame), len(frame)) + body
    return out


def check(condition, what):
    if not condition:
        raise SystemExit(f"import_pcap self-test failed: {what}")


def run_case(work, name, content):
    """Import one synthetic capture; return the written seeds, or the error."""
    capture = work / f"{name}.pcap"
    capture.write_bytes(content)
    out = work / name
    try:
        import_captures(out, [capture])
    except CaptureError as error:
        return str(error)
    return {str(f.relative_to(out)): f.read_bytes() for f in out.rglob("*") if f.is_file()}


def self_test():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        tagged = [synthetic_frame(0xFA, (0x8100,)), synthetic_frame(0xFE, (0x88A8, 0x8100))]
        seeds = run_case(work, "tags", synthetic_capture(tagged, order=">"))
        check(sorted(name.split("/")[0] for name in seeds) == ["acmp_adp", "adp", "maap"],
              "C-tagged ADP and stacked-tag MAAP frames reach their harnesses")
        check(all(seed[2 + 6:2 + 12] == PEER_MAC and seed[2 + 12:2 + 14] == b"\x22\xf0" for seed in seeds.values()),
              "every seed is untagged and comes from the harness peer")
        check(isinstance(run_case(work, "short", b"\xd4\xc3\xb2\xa1"), str), "a short file is refused by name")
        check(isinstance(run_case(work, "pcapng", bytes.fromhex("0a0d0d0a") + bytes(28)), str), "pcapng is refused")
        cut = synthetic_capture([synthetic_frame(0xFC), synthetic_frame(0xFE)], truncate_last=3)
        check(sorted(name.split("/")[0] for name in run_case(work, "truncated", cut)) == ["acmp"],
              "a truncated last frame is skipped and the earlier one kept")
    print("import_pcap self-test: tags, addresses, short, pcapng and truncated cases pass")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, help="seed directory, as make_seeds writes")
    parser.add_argument("--self-test", action="store_true", help="check the importer on synthetic captures")
    parser.add_argument("captures", type=Path, nargs="*")
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    if args.out is None or not args.captures:
        parser.error("give --out and at least one capture, or --self-test")
    try:
        count = import_captures(args.out, args.captures)
    except (CaptureError, OSError) as error:
        print(f"import_pcap: {error}", file=sys.stderr)
        return 1
    print(f"import_pcap: {count} distinct control frames written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
