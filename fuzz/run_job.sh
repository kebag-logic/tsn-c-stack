#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Run one restartable fuzz job: one libFuzzer process on one harness.
#
# Usage: FUZZ_WORK=DIR fuzz/run_job.sh HARNESS SEED [SECONDS]
#   HARNESS  adp, acmp, acmp_adp or maap
#   SEED     the libFuzzer random seed, a positive integer
#   SECONDS  run time, default 1200 (20 minutes)
# ASAN_OPTIONS, when the caller sets it, replaces this script's defaults
# (quarantine_size_mb=64:detect_leaks=1) whole.
# FUZZ_WORK is a scratch directory outside the checkout, one per checkout. Each
# job, under a lock, rebuilds what changed in FUZZ_WORK/build, writes the
# generated seeds into FUZZ_WORK/seeds once per build of make_seeds, and adds
# every seed of FUZZ_WORK/seeds/HARNESS, generated or imported, to the shared
# corpus FUZZ_WORK/corpus/HARNESS that it lacks. So seeds may be imported
# before or after any job, any number of jobs may run at once, and a job that
# stops early loses only its own time. A seed whose content make_seeds changed
# replaces the corpus copy of the same name. Each run appends to
# FUZZ_WORK/logs/HARNESS-SEED.log and writes its findings to
# FUZZ_WORK/artifacts/HARNESS/ as SEED-START-PID-KIND-HASH (START in Unix
# seconds, PID this script's), its own run name first, so that each run counts
# only its own findings.
#
# Exit status (docs/FUZZING.md, Run), from this run's artifacts alone:
#   0  the time ended without a finding
#   1  a finding: a crash, leak, sanitizer report, broken invariant or OOM
#   2  usage error
#   3  setup failure (work directory, log, build, seeds, or libFuzzer stopped with no artifact)
#   4  only a timeout: replay the input alone to tell a hang from host load
#   5  a stop (docs/FUZZING.md, Stops), with no input from this run
set -euo pipefail
shopt -s nullglob

# Only the classification at the end may exit with 1, the status of a finding.
# set -e ends the script with the status of the command that failed, which is
# 1 for most commands, so any other exit with 1 becomes 3, a setup failure.
trap '(($? != 1)) || exit 3' EXIT

usage() {
	echo "usage: FUZZ_WORK=DIR $0 adp|acmp|acmp_adp|maap SEED [SECONDS]" >&2
	exit 2
}

setup_failed() {
	echo "$0: setup failed: $1" >&2
	exit 3
}

[[ $# -eq 2 || $# -eq 3 ]] || usage
harness=$1
seed=$2
seconds=${3:-1200}
case $harness in adp | acmp | acmp_adp | maap) ;; *) usage ;; esac
[[ $seed =~ ^[1-9][0-9]*$ && $seconds =~ ^[1-9][0-9]*$ ]] || usage
[[ -n ${FUZZ_WORK:-} ]] || { echo "$0: set FUZZ_WORK to a scratch directory" >&2; exit 2; }

# Physical paths on both sides, so a symlinked checkout path cannot hide a
# FUZZ_WORK inside the checkout.
source_dir=$(cd "$(dirname "$0")" && pwd -P)
checkout=$(dirname "$source_dir")
work=$(realpath -m "$FUZZ_WORK")
[[ $work/ != "$checkout"/* ]] || { echo "$0: FUZZ_WORK must lie outside the checkout" >&2; exit 2; }

build=$work/build
seeds=$work/seeds
corpus=$work/corpus/$harness
artifacts=$work/artifacts/$harness
log=$work/logs/$harness-$seed.log
mkdir -p "$work/logs" "$seeds" "$corpus" "$artifacts"

# Copy each seed the corpus lacks or holds with other content, by name, so
# that a later import or a regenerated seed reaches the corpus and a restart
# copies nothing twice.
add_seeds() {
	for seed_file in "$seeds/$harness"/*; do
		cmp -s "$seed_file" "$corpus/${seed_file##*/}" || cp "$seed_file" "$corpus/"
	done
}

# CMake writes its cache first: only .configured marks a finished configure.
# The generated seeds are current while their stamp is newer than make_seeds.
prepare() {
	flock 9
	if [[ ! -f $build/.configured ]]; then
		cmake -S "$source_dir" -B "$build" -DCMAKE_C_COMPILER=clang >/dev/null
		touch "$build/.configured"
	fi
	cmake --build "$build" >/dev/null
	if [[ ! $seeds/.generated -nt $build/make_seeds ]]; then
		"$build/make_seeds" "$seeds"
		touch "$seeds/.generated"
	fi
	add_seeds
}

# Stops (docs/FUZZING.md, Stops). Each step runs as a background child, so
# that the trap can signal it and the script can wait for its status. The
# setup step (the lock wait, the build, the seeding) starts under job control
# (set -m) in a process group of its own, so one kill ends all of its
# processes. libFuzzer stays in this script's process group, so a signal sent
# to the group reaches it directly. The trap records the stop and sends the
# step SIGTERM; `|| :` keeps the trap from failing under set -e once the step
# has exited.
target=
stopped=false
trap 'stopped=true; interrupted=true; [[ -z $target ]] || kill -TERM -- "$target" 2>/dev/null || :' INT TERM

# Set rc to the child's own exit status. A trapped signal ends a wait early,
# so wait again until a wait ends without one.
wait_for_child() {
	while :; do
		interrupted=false
		rc=0
		wait "$child" || rc=$?
		$interrupted || return 0
	done
}

# Make the step just started ($1, signalled as $2) the trap's target, and
# signal it at once if a stop came before it could be.
track_step() {
	child=$1
	target=$2
	if $stopped; then
		kill -TERM -- "$target" 2>/dev/null || :
	fi
}

# Report a stop with the message $1, and exit 5.
stopped_exit() {
	echo "$0: $1" >&2
	exit 5
}

set -m
(set -e; prepare) 9>"$work/build.lock" &
set +m
track_step "$!" "-$!"
wait_for_child
if $stopped; then
	stopped_exit "stopped by a signal during setup, with no artifact"
fi
((rc == 0)) || setup_failed "build or seeding of $harness, status $rc"

# The run's name prefixes its artifacts, so the run is classified by the
# inputs it wrote, not by libFuzzer's exit status alone or by another job's.
run=$seed-$(date +%s)-$$
printf '=== %s run_job.sh %s seed %s for %s s, artifacts %s-*\n' "$(date -Iseconds)" "$harness" "$seed" "$seconds" \
	"$run" >>"$log"

# A smaller allocator quarantine keeps many concurrent jobs within memory.
# Inputs run in milliseconds; the 25 s timeout allows for a loaded host.
export ASAN_OPTIONS=${ASAN_OPTIONS:-quarantine_size_mb=64:detect_leaks=1}

"$build/fuzz_$harness" -seed="$seed" -max_total_time="$seconds" -timeout=25 -rss_limit_mb=2048 \
	-dict="$source_dir/avtp_control.dict" -artifact_prefix="$artifacts/$run-" "$corpus" >>"$log" 2>&1 &
track_step "$!" "$!"
wait_for_child

((rc == 0)) && exit 0
findings=("$artifacts/$run-"crash-* "$artifacts/$run-"leak-* "$artifacts/$run-"oom-*)
timeouts=("$artifacts/$run-"timeout-*)
# A finding is the one exit with 1, so lift the guard set at the top.
((${#findings[@]} == 0)) || { trap - EXIT; exit 1; }
((${#timeouts[@]} == 0)) || exit 4
# libFuzzer exits 72 when SIGINT or SIGTERM interrupts it; a stop that came
# before libFuzzer installed its handlers ends it with 128 plus the signal.
if ((rc == 72)) || $stopped; then
	stopped_exit "stopped by a signal, with no artifact; see $log"
fi
setup_failed "libFuzzer exited $rc without an artifact; see $log"
