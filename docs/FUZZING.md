# Receive-path fuzzing

The [fuzz directory](../fuzz/) holds one [libFuzzer](https://llvm.org/docs/LibFuzzer.html) harness per network receive path.
Each harness runs the core as shipped, with its debug assertions on, under AddressSanitizer and UndefinedBehaviorSanitizer.
Fake ports check what the core sends and reports, so a wrong frame is a finding as well as a memory error.
The harnesses are a separate CMake project. The library build and its [gates](VERIFICATION.md) do not change.

## Harnesses

| Harness | Entry point | State reached before and between frames | Checks beyond the sanitizers |
|---|---|---|---|
| [fuzz_adp](../fuzz/fuzz_adp.c) | `adp_rx` | Enabled, first ENTITY_AVAILABLE sent; then timers, polls, link, grandmaster, enable and refused sends. | Every sent frame is one 82-octet ADPDU from this entity ([IEEE 1722.1-2021](https://standards.ieee.org/ieee/1722.1/6670/) Figure 6-1); timer delays stay within [Milan v1.2](https://avnu.org/resource/milan-specification/) Table 5.50; owed departures stay bounded; no re-entry. |
| [fuzz_acmp](../fuzz/fuzz_acmp.c) | `acmp_rx` | Two interfaces, four sinks, four sources; timers across the 32-bit clock wrap, polls, locks, refused sends, SRP and stream-start events. | Sent frames are 70-octet ACMPDUs naming this entity (Figure 8-1); port calls name configured sinks and interfaces; a ready core accepts every frame and a declined frame calls no port ([ACMP owed bound](PORTING.md#acmp-owed-bound)); a sink is UNBOUND exactly when unbound (Milan v1.2 Table 5.28). |
| [fuzz_acmp_adp](../fuzz/fuzz_acmp_adp.c) | `acmp_adp_rx` | As fuzz_acmp, with every sink bound to its own talker first, so discovery runs (Milan v1.2 5.6.4). | As fuzz_acmp. |
| [fuzz_maap](../fuzz/fuzz_maap.c) | `maap_rx` | Probing eight addresses; then timers, polls, operational changes, refused sends, release and restart. | Sent frames are 60-octet MAAPDUs; PROBE and ANNOUNCE request ranges in the pool, and a DEFEND reports only held addresses ([IEEE 1722-2016](https://standards.ieee.org/ieee/1722/5979/) Annex B); timer delays lie in their B.3.4 windows. |

The library has no AECP or PTP parser. The cores read gPTP state through the `gptp` port, so neither has a harness here.

Each input is a sequence of records, described in [fuzz_record.h](../fuzz/fuzz_record.h) and [fuzz_ops.h](../fuzz/fuzz_ops.h).
A record is one operation octet, one length octet and that many payload octets.
A received frame is copied into a buffer of exactly its length, so a read past the frame is reported.

## Build

Install [Clang](https://clang.llvm.org/) with its libFuzzer runtime and [CMake](https://cmake.org/).
Set `FUZZ_WORK` to a scratch directory outside the checkout, then run from the repository root:

```sh
cmake -S fuzz -B "$FUZZ_WORK/build" -DCMAKE_C_COMPILER=clang
cmake --build "$FUZZ_WORK/build"
"$FUZZ_WORK/build/make_seeds" "$FUZZ_WORK/seeds"
```

[make_seeds](../fuzz/make_seeds.c) writes one seed directory per harness.
ADPDUs come from the core's encoder, `adp_build`, and MAAPDUs from the frames a MAAP instance queues.
ACMPDUs come from the Figure 8-1 layout in [acmp_frame.c](../fuzz/acmp_frame.c), since the core's encoder is private.
The [dictionary](../fuzz/avtp_control.dict) lists field values and the harness identities.

Captured frames can be added as seeds with [import_pcap.py](../fuzz/import_pcap.py).
It reads classic pcap files, drops VLAN tags and replaces the MAC addresses with the harness identities.
Imported seeds keep the entity and stream identifiers of the captured devices. Keep them out of the repository.

```sh
python3 fuzz/import_pcap.py --out "$FUZZ_WORK/seeds" capture.pcap
```

## Run

[run_job.sh](../fuzz/run_job.sh) runs one restartable job: one libFuzzer process on one harness, for a given seed and time.
It builds and seeds `FUZZ_WORK` on first use, under a lock, so concurrent jobs are safe.
Jobs on one harness share `$FUZZ_WORK/corpus/HARNESS`, so a stopped job loses only its own time.

```sh
FUZZ_WORK="$FUZZ_WORK" fuzz/run_job.sh acmp 7 1200
```

[fuzz-jobs.txt](../fuzz/fuzz-jobs.txt) gives one 20-minute job line per harness for a queue of idle cores.
Replace `{seed}` with any positive integer; use a different seed for each concurrent job.
A job exits 0 when its time ends without a finding.

## Reproduce a finding

A finding stops its job with a non-zero exit and an input in `$FUZZ_WORK/artifacts/HARNESS/`.
The job's log, `$FUZZ_WORK/logs/HARNESS-SEED.log`, names the sanitizer report or the broken invariant.
Run the harness on that input to reproduce it, and minimise it before writing a regression test:

```sh
"$FUZZ_WORK/build/fuzz_acmp" "$FUZZ_WORK/artifacts/acmp/crash-HASH"
"$FUZZ_WORK/build/fuzz_acmp" -minimize_crash=1 -runs=100000 "$FUZZ_WORK/artifacts/acmp/crash-HASH"
```

Decode the input with the record layout above to recover the frames and events.
A regression test replays them through the public API in the [host tests](../tests/), as [CONTRIBUTING](../CONTRIBUTING.md) requires.
