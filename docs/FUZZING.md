# Receive-path fuzzing

The [fuzz directory](../fuzz/) holds one [libFuzzer](https://llvm.org/docs/LibFuzzer.html) harness per network receive path.
Each harness runs the core as shipped, with its debug assertions on, under AddressSanitizer and UndefinedBehaviorSanitizer.
Fake ports check every port call the core makes and every frame it sends, so a misaddressed frame or a call on the wrong interface is a finding, as a memory error is.
The harnesses are a separate CMake project. The library build and its [gates](VERIFICATION.md) do not change.

## Harnesses

| Harness | Entry point | State reached before and between frames | Checks beyond the sanitizers |
|---|---|---|---|
| [fuzz_adp](../fuzz/fuzz_adp.c) | `adp_rx` | Enabled, first ENTITY_AVAILABLE sent; then timers, polls, link, grandmaster, enable and refused sends. | Every port call names the entity's interface. Every sent frame is one 82-octet ADPDU from this entity ([IEEE 1722.1-2021](https://standards.ieee.org/ieee/1722.1/6670/) Figure 6-1), to the ADP multicast address (Table B.1) from the entity's MAC. Each timer arm lies in its own kind's window: the advertise timer is 5 s, a delay at most 4 s ([Milan v1.2](https://avnu.org/resource/milan-specification/) Table 5.50), a startup delay at most 2 s (5.6.3.5.2). Owed departures stay bounded; no call re-enters the core. |
| [fuzz_acmp](../fuzz/fuzz_acmp.c) | `acmp_rx` | Two interfaces, four sinks, four sources; timers across the 32-bit clock wrap, polls, locks, refused sends, SRP and stream-start events. | Every port call names a configured interface, and the sink's own where it names a sink; sink and source indices are configured. Every sent frame is one 70-octet ACMPDU naming this entity (Figure 8-1), to the ACMP multicast address (Table B.1) from the sending interface's MAC. A ready core accepts every frame and a declined frame calls no port ([ACMP owed bound](PORTING.md#acmp-owed-bound)). A sink is UNBOUND exactly when unbound (Milan v1.2 Table 5.28). |
| [fuzz_acmp_adp](../fuzz/fuzz_acmp_adp.c) | `acmp_adp_rx` | As fuzz_acmp, with every sink bound to its own talker first, so discovery runs (Milan v1.2 5.6.4); the setup checks each binding. | The fake-port checks and sink invariants of fuzz_acmp. The owed-bound check applies to `acmp_rx` only, so it is not made here. |
| [fuzz_maap](../fuzz/fuzz_maap.c) | `maap_rx` | Probing eight addresses; then timers, polls, operational changes, refused sends, release and restart. | Every port call names the instance's interface. Every sent frame is one 60-octet MAAPDU from the instance's MAC. A PROBE or ANNOUNCE goes to the MAAP multicast address and requests a range in the pool ([IEEE 1722-2016](https://standards.ieee.org/ieee/1722/5979/) B.4, Tables B.9 and B.10). A DEFEND goes to a prober that was heard and reports only held addresses as conflicting. A timer waits in the probe window while probes remain and in the announce window after (B.3.4, Table B.8). Published ranges lie in the pool. |

The library has no AECP or PTP parser. The cores read gPTP state through the `gptp` port, so neither has a harness here.
The sent-frame and timer-window checks spell their protocol values in the harness rather than reading them from the core's headers, so a wrong core constant cannot pass its own check.

Each input is a sequence of records, described in [fuzz_record.h](../fuzz/fuzz_record.h) and [fuzz_ops.h](../fuzz/fuzz_ops.h).
A record is one operation octet, one length octet and that many payload octets.
A received frame is copied into a buffer of exactly its length, so a read past the frame is reported.
The field offsets of every frame the harnesses build or check are in [pdu_layout.h](../fuzz/pdu_layout.h).

The [coding standard](CODING_STANDARD.md)'s closed comment contract and its gates cover `src/`, `include/`, `tests/` and `examples/`.
Files under `fuzz/` are outside them, so each starts with a prose header that states its purpose, inputs, outputs and use.

## Build

Install [Clang](https://clang.llvm.org/) with its libFuzzer runtime and [CMake](https://cmake.org/).
The job script needs Bash, GNU coreutils and GNU diffutils, and `flock` from util-linux; the capture importer needs Python 3.
Set `FUZZ_WORK` to a scratch directory outside the checkout, one per checkout, then run from the repository root:

```sh
cmake -S fuzz -B "$FUZZ_WORK/build" -DCMAKE_C_COMPILER=clang
cmake --build "$FUZZ_WORK/build"
"$FUZZ_WORK/build/make_seeds" "$FUZZ_WORK/seeds"
```

[make_seeds](../fuzz/make_seeds.c) writes one seed directory per harness.
ADPDUs come from the core's encoder, `adp_build`, and MAAPDUs from the frames a MAAP instance queues.
ACMPDUs come from the Figure 8-1 layout in [acmp_frame.c](../fuzz/acmp_frame.c), since the core's encoder is private.
The [dictionary](../fuzz/avtp_control.dict) lists field values and the harness identities.

Captured frames can be added as seeds with [import_pcap.py](../fuzz/import_pcap.py), before or after any job.
It reads classic pcap files, drops C-tags and S-tags and replaces the MAC addresses with the harness identities.
It refuses a file that is not a classic Ethernet capture, naming it, and reports and skips a truncated record.
It cuts a frame longer than a record's 255 octets, and reports the cut once, with the file and the frame's length; repeats are found after the cut.
Imported seeds keep the entity and stream identifiers of the captured devices. Keep them out of the repository.
`--self-test` imports synthetic captures and checks the name and content of every seed written, every report on standard error, and the exit status of a refusal.
Its cases cover all four pcap magics, the link-type and file refusals, tags, other EtherTypes and subtypes, repeats, the address rewriting, long frames and truncations.

```sh
python3 fuzz/import_pcap.py --out "$FUZZ_WORK/seeds" capture.pcap
python3 fuzz/import_pcap.py --self-test
```

## Run

[run_job.sh](../fuzz/run_job.sh) runs one restartable job: one libFuzzer process on one harness, for a given seed and time.
Under a lock, each job rebuilds what changed and writes the generated seeds once for each build of `make_seeds`.
It then adds every seed of `$FUZZ_WORK/seeds/HARNESS` that the shared corpus `$FUZZ_WORK/corpus/HARNESS` lacks or holds with other content.
So a seed that `make_seeds` regenerated with new content replaces the corpus copy of the same name, and generated and imported seeds reach the corpus in either order. The lock makes concurrent jobs safe.
A seed that a later `make_seeds` no longer writes stays in `$FUZZ_WORK/seeds` and in the corpus; start a new `FUZZ_WORK` to drop it.
Each run appends to `$FUZZ_WORK/logs/HARNESS-SEED.log`, so a restart keeps the earlier log.
Each run names its artifacts `SEED-START-PID-KIND-HASH`: its seed, its start time in Unix seconds and the job script's process ID, then libFuzzer's kind and hash. It classifies its exit by those alone.
A finding of another job on the same harness does not change it.
The job sets `ASAN_OPTIONS=quarantine_size_mb=64:detect_leaks=1` unless the caller has set `ASAN_OPTIONS`; a caller's value replaces both.

```sh
FUZZ_WORK="$FUZZ_WORK" fuzz/run_job.sh acmp 7 1200
```

[fuzz-jobs.txt](../fuzz/fuzz-jobs.txt) gives one 20-minute job line per harness for a queue of idle cores.
Replace `{seed}` with any positive integer; use a different seed for each concurrent job.

| Exit | Meaning | What to do |
|---|---|---|
| 0 | The time ended without a finding. | Nothing. |
| 1 | A finding: a crash, leak, sanitizer report, broken invariant or OOM, with a `crash-`, `leak-` or `oom-` input. | Reproduce it as below. |
| 2 | A usage error, including a `FUZZ_WORK` inside the checkout, through any symlinked path. | Fix the command. |
| 3 | A setup failure: the work directory or the job log cannot be written, the build or seeding failed, or libFuzzer stopped without writing an input. | Read the job's standard error and log. |
| 4 | Only a timeout, with a `timeout-` input. | Triage it as below. |
| 5 | A stop, as defined under [Stops](#stops), with no `crash-`, `leak-`, `oom-` or `timeout-` input from this run. | Restart the job if its time is still wanted. |

### Stops

This is the whole contract for stopping a job:

- C1, restartable: a job that ends by itself, or is stopped as C4 and C5 describe, loses only its own time.
  This holds at any moment, and `FUZZ_WORK` stays usable by later and concurrent jobs.
- C2, order: a job's exit status is the first that applies.
  It is 0 if libFuzzer ended cleanly, 1 for a finding input and 4 for only a timeout input.
  Otherwise it is 5 for a stop, and 3 for anything else.
- C3, a stop: the script received SIGTERM or SIGINT before it exited, or libFuzzer reported an interruption (its status 72).
  Either is a stop only when this run wrote no `crash-`, `leak-`, `oom-` or `timeout-` input; with one, C2 gives 1 or 4.
- C4, how to stop: send SIGTERM to the job script or to its process group.
  Then no build, seeding or libFuzzer process outlives the job.
- C5, SIGINT: it acts as SIGTERM where the shell delivers it.
  A job started with SIGINT ignored, as a non-interactive shell starts its background jobs, may not see it: use SIGTERM.
- C6, not covered: a signal sent only to a child process of the job is not specified.
  A SIGKILL, or a stop before the script has set its handler, ends the script with 128 plus the signal number.
  After a SIGKILL to the script, its running step may outlive it.
  A SIGKILL that reaches the build's own processes, or a host failure, can leave an unfinished program in the build directory.
  Later jobs then exit 3.
  Delete `FUZZ_WORK/build`, and the next job rebuilds it.
  Without a writable standard error, a usage error or a stop exits 3.
- C7, timeout: under [timeout](https://www.gnu.org/software/coreutils/manual/html_node/timeout-invocation.html), the command exits with timeout's own status 124.
  The job log records a stop while libFuzzer runs; a stop during setup is reported on standard error only.
- C8, one `FUZZ_WORK` per checkout: this is an instruction, and the script does not check it.
  A build directory keeps building the source it was configured from, so a second checkout would fuzz the first one's code.

A `slow-unit-` input is information, not a finding, and does not change the exit status.

## Reproduce a finding

A finding's input is in `$FUZZ_WORK/artifacts/HARNESS/`, named after the run that wrote it; the run's header line in the log names that prefix.
The job's log names the sanitizer report or the broken invariant.
Run the harness on that input to reproduce it, and minimise it before writing a regression test.
Write the minimised input under `FUZZ_WORK`, so that nothing lands in the checkout:

```sh
"$FUZZ_WORK/build/fuzz_acmp" "$FUZZ_WORK/artifacts/acmp/RUN-crash-HASH"
"$FUZZ_WORK/build/fuzz_acmp" -minimize_crash=1 -runs=100000 \
  -exact_artifact_path="$FUZZ_WORK/minimized-acmp" "$FUZZ_WORK/artifacts/acmp/RUN-crash-HASH"
```

Triage a timeout by replaying its input alone on an idle core, as in the first command.
If libFuzzer reports it executed within a second, the timeout came from host load, and the input is not a finding.
If the replay also stops on the timeout, the input is a hang: treat it as a finding.

Decode the input with the record layout above to recover the frames and events.
A regression test replays them through the public API in the [host tests](../tests/), as [CONTRIBUTING](../CONTRIBUTING.md) requires.
