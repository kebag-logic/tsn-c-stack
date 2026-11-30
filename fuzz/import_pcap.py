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
destination becomes the harnesses' entity. Each distinct record, the frame cut
to one record's 255 octets when it is longer, is written as a one-record seed
(fuzz_record.h) into the directory of every harness that receives its
subtype: ADP to adp and acmp_adp, ACMP to acmp and MAAP to maap.
A record that runs past the end of its file is reported, naming the file and
the octet offset, and skipped. A frame longer than a record's 255 octets is
cut, and the cut is reported once, with the file and the frame's length;
repeats are found after the cut. The PDU bodies keep
their entity and stream identifiers, so keep imported seeds out of the
repository. Exits 1, naming the file, for a file that is not a classic
Ethernet pcap file.
--self-test imports synthetic captures and checks every rule above: the name
and content of every seed written, every report on standard error, and the
exit status of a refusal.
"""
import argparse
import contextlib
import hashlib
import io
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


def write_seed(out, harness, record):
    """The one-record seed of a frame already cut to a record's RECORD_MAX octets."""
    directory = out / harness
    directory.mkdir(parents=True, exist_ok=True)
    name = "capture-" + hashlib.sha1(record).hexdigest()[:12]
    (directory / name).write_bytes(bytes([RECORD_RX, len(record)]) + record)


def import_captures(out, captures):
    """Write the seeds of every capture; return the distinct records written.

    A frame is cut to one record before repeats are found, so a repeated
    record is skipped and the count is that of distinct records, each written
    as one seed for every harness that receives its subtype.
    """
    seen = set()
    written = 0
    for capture in captures:
        for raw in frames(capture):
            frame = untagged(raw)
            if frame is None or struct.unpack(">H", frame[12:14])[0] != ETHERTYPE_AVTP:
                continue
            whole = neutral_addresses(frame)
            record = whole[:RECORD_MAX]
            if record[14] not in HARNESSES or record in seen:
                continue
            seen.add(record)
            if len(whole) > RECORD_MAX:
                print(f"{capture}: a {len(whole)}-octet frame is cut to the {RECORD_MAX} octets of one record",
                      file=sys.stderr)
            for harness in HARNESSES[record[14]]:
                write_seed(out, harness, record)
            written += 1
    return written


# ---- self-test ------------------------------------------------------------
# Each case imports a synthetic capture and compares every seed written, name
# and content, with what the rules above give. The expected values are spelled
# here, not taken from the importer's tables, so a wrong table entry fails.

# The harness identities of fuzz_ops.h and the ADP multicast destination.
TEST_PEER = bytes.fromhex("020000000002")
TEST_ENTITY = bytes.fromhex("020000000001")
TEST_GROUP = bytes.fromhex("91e0f0010000")
TEST_INDIVIDUAL = bytes.fromhex("0a0000000007")
TEST_SOURCE = bytes.fromhex("0a0000000009")
# The harnesses each control subtype reaches (IEEE 1722-2016 Table 6).
TEST_ROUTES = {0xFA: ["acmp_adp", "adp"], 0xFC: ["acmp"], 0xFE: ["maap"]}
# Classic pcap magic numbers: microsecond and nanosecond, as each byte order
# writes them.
TEST_MAGICS = {"usec": 0xA1B2C3D4, "nsec": 0xA1B23C4D}


def synthetic_frame(subtype, destination=TEST_GROUP, tags=(), ethertype=0x22F0, body_octets=67):
    out = destination + TEST_SOURCE
    for tpid in tags:
        out += tpid.to_bytes(2, "big") + (2).to_bytes(2, "big")
    return out + ethertype.to_bytes(2, "big") + bytes([subtype]) + bytes(range(body_octets))


def synthetic_capture(frames_in, order="<", magic=TEST_MAGICS["usec"], linktype=1, tail=b""):
    """A classic pcap file of frames_in, in struct byte order `order`.

    magic and linktype fill the file header; tail is raw octets after the last
    record, for the truncation cases.
    """
    out = struct.pack(order + "IHHiIII", magic, 2, 4, 0, 0, 65535, linktype)
    for frame in frames_in:
        out += struct.pack(order + "IIII", 0, 0, len(frame), len(frame)) + frame
    return out + tail


def expected_seeds(subtype, destination=TEST_GROUP, body_octets=67):
    """The seeds of one frame: untagged, from the peer, and its destination."""
    frame = destination + TEST_PEER + b"\x22\xf0" + bytes([subtype]) + bytes(range(body_octets))
    record = frame[:255]
    name = "capture-" + hashlib.sha1(record).hexdigest()[:12]
    return {f"{harness}/{name}": b"\x00" + bytes([len(record)]) + record for harness in TEST_ROUTES[subtype]}


def check(condition, what):
    if not condition:
        raise SystemExit(f"import_pcap self-test failed: {what}")


def run_case(work, name, content):
    """Import one capture: (count, {seed name: content}, its reports), or the refusal text.

    The reports on standard error are captured, so the self-test checks them
    and prints none of them.
    """
    capture = work / f"{name}.pcap"
    capture.write_bytes(content)
    out = work / name
    reports = io.StringIO()
    try:
        with contextlib.redirect_stderr(reports):
            count = import_captures(out, [capture])
    except CaptureError as error:
        return str(error)
    seeds = {str(f.relative_to(out)): f.read_bytes() for f in out.rglob("*") if f.is_file()}
    return count, seeds, reports.getvalue()


def check_formats(work):
    """Every magic in each byte order; tags, other EtherTypes, other subtypes, repeats."""
    case_frames = [synthetic_frame(0xFA), synthetic_frame(0xFC, tags=(0x8100,)),
                   synthetic_frame(0xFE, tags=(0x88A8, 0x8100)), synthetic_frame(0xFA, ethertype=0x0800),
                   synthetic_frame(0x02), synthetic_frame(0xFA)]
    want = {**expected_seeds(0xFA), **expected_seeds(0xFC), **expected_seeds(0xFE)}
    for order, endian in (("<", "le"), (">", "be")):
        for kind, magic in TEST_MAGICS.items():
            result = run_case(work, f"formats-{kind}-{endian}", synthetic_capture(case_frames, order, magic))
            check(result == (3, want, ""), f"the {kind} {endian} capture gives each distinct frame's seeds exactly")


def check_addresses(work):
    """An individual destination becomes the entity; a group one is kept."""
    result = run_case(work, "addresses", synthetic_capture([synthetic_frame(0xFC, destination=TEST_INDIVIDUAL)]))
    check(result == (1, expected_seeds(0xFC, destination=TEST_ENTITY), ""),
          "an individual destination becomes the harness entity and the source the peer")


def check_long_frame(work):
    """A frame longer than one record is cut to 255 octets and reported once; one of 255 is not cut."""
    long_frame = synthetic_frame(0xFE, body_octets=250)
    # The same first 255 octets with another tail: a repeat once both are cut.
    same_record = long_frame[:-1] + bytes([long_frame[-1] ^ 0xFF])
    result = run_case(work, "long", synthetic_capture([long_frame, same_record]))
    check(result[:2] == (1, expected_seeds(0xFE, body_octets=250)), "long frames are cut to one record")
    check(result[2].count("long.pcap: a 265-octet frame is cut") == 1 and result[2].count("\n") == 1,
          "the cut is reported once, with the file and the frame's length")
    exact = run_case(work, "exact", synthetic_capture([synthetic_frame(0xFE, body_octets=240)]))
    check(exact == (1, expected_seeds(0xFE, body_octets=240), ""), "a 255-octet frame is neither cut nor reported")


def check_refusals(work):
    """Files that are not classic Ethernet captures are refused, naming them, and the command exits 1."""
    refusals = {"short": b"\xd4\xc3\xb2\xa1", "pcapng": bytes.fromhex("0a0d0d0a") + bytes(28),
                "not-ethernet": synthetic_capture([synthetic_frame(0xFA)], linktype=105)}
    for name, content in refusals.items():
        result = run_case(work, name, content)
        check(isinstance(result, str) and name in result, f"the {name} file is refused by name")
        message = io.StringIO()
        with contextlib.redirect_stderr(message):
            status = main(["--out", str(work / f"{name}-command"), str(work / f"{name}.pcap")])
        check(status == 1 and f"{name}.pcap" in message.getvalue(), f"the command exits 1 for the {name} file")


def check_truncation(work):
    """A truncated frame or record header ends the file; earlier frames are kept."""
    kept = synthetic_frame(0xFC)
    # The cut frame is a real AVTP control frame, so writing it anyway would show.
    cut = synthetic_frame(0xFE)
    cut_frame = synthetic_capture([kept]) + struct.pack("<IIII", 0, 0, len(cut) + 4, len(cut) + 4) + cut
    cut_header = synthetic_capture([kept], tail=bytes(9))
    # The second record starts after the 24-octet file header and the first record.
    offset = 24 + 16 + len(kept)
    for name, content, what in (("cut-frame", cut_frame, "frame"), ("cut-header", cut_header, "record header")):
        result = run_case(work, name, content)
        check(result[:2] == (1, expected_seeds(0xFC)), f"the {name} capture keeps the frame before the truncation")
        check(f"{name}.pcap: {what} at octet {offset} is truncated" in result[2],
              f"the {name} report names the file and the octet")


def self_test():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        check_formats(work)
        check_addresses(work)
        check_long_frame(work)
        check_refusals(work)
        check_truncation(work)
    print("import_pcap self-test: four formats, tags, EtherTypes, subtypes, repeats, addresses, "
          "long frames, seed contents, reports, refusals, exit status and truncations pass")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", type=Path, help="seed directory, as make_seeds writes")
    parser.add_argument("--self-test", action="store_true", help="check the importer on synthetic captures")
    parser.add_argument("captures", type=Path, nargs="*")
    args = parser.parse_args(argv)
    if args.self_test:
        return self_test()
    if args.out is None or not args.captures:
        parser.error("give --out and at least one capture, or --self-test")
    try:
        count = import_captures(args.out, args.captures)
    except (CaptureError, OSError) as error:
        print(f"import_pcap: {error}", file=sys.stderr)
        return 1
    print(f"import_pcap: {count} distinct control records written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
