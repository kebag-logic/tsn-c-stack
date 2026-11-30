#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Run one restartable fuzz job: one libFuzzer process on one harness.
#
# Usage: FUZZ_WORK=DIR fuzz/run_job.sh HARNESS SEED [SECONDS]
#   HARNESS  adp, acmp, acmp_adp or maap
#   SEED     the libFuzzer random seed, a positive integer
#   SECONDS  run time, default 1200 (20 minutes)
# FUZZ_WORK is a scratch directory outside the checkout. Each job, under a
# lock, rebuilds what changed in FUZZ_WORK/build, writes the generated seeds
# into FUZZ_WORK/seeds once per build of make_seeds, and adds every seed of
# FUZZ_WORK/seeds/HARNESS, generated or imported, to the shared corpus
# FUZZ_WORK/corpus/HARNESS that it lacks. So seeds may be imported before or
# after any job, any number of jobs may run at once, and a job that stops
# early loses only its own time. A seed whose content make_seeds changed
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
#   3  setup failure (build, seeds, or libFuzzer stopped with no artifact)
#   4  only a timeout: replay the input alone to tell a hang from host load
#   5  a SIGTERM or SIGINT stopped the job, with no artifact. It may be sent to
#      this script, its process group or the step running now, during setup
#      or while libFuzzer runs; the trap below ends that step either way.
set -euo pipefail
shopt -s nullglob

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

# The generated seeds are current while their stamp is newer than make_seeds.
prepare() {
	flock 9
	# A FUZZ_WORK serves one checkout: a build configured from another
	# checkout's source would fuzz that source instead of this one.
	if [[ -f $build/CMakeCache.txt ]] &&
		! grep -qxF "CMAKE_HOME_DIRECTORY:INTERNAL=$source_dir" "$build/CMakeCache.txt"; then
		echo "$0: $build was configured from another checkout; use one FUZZ_WORK per checkout" >&2
		return 1
	fi
	if [[ ! -f $build/CMakeCache.txt ]]; then
		cmake -S "$source_dir" -B "$build" -DCMAKE_C_COMPILER=clang >/dev/null
	fi
	cmake --build "$build" >/dev/null
	if [[ ! $seeds/.generated -nt $build/make_seeds ]]; then
		"$build/make_seeds" "$seeds"
		touch "$seeds/.generated"
	fi
	add_seeds
}

# Stops. A SIGTERM or SIGINT, sent to this script, its process group or the
# step running now, ends the job with exit 5 at any point. Each step runs as
# a background child, and the trap sends it SIGTERM: first the setup step (the
# lock wait, the build, the seeding), in a process group of its own so that one
# kill ends all of its processes; then libFuzzer, in this script's process
# group so that a signal to the group also reaches it directly. libFuzzer
# stops on SIGTERM as on SIGINT. The trap only records the stop and signals
# the step; `|| :` keeps it from failing under set -e when the step has already
# exited, so a late stop cannot change the classification.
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

# $1 names the step the stop ended.
stopped_exit() {
	echo "$0: stopped by a signal $1, with no artifact" >&2
	exit 5
}

# Job control (set -m) starts the setup step in a process group of its own.
set -m
(set -e; prepare) 9>"$work/build.lock" &
set +m
track_step "$!" "-$!"
wait_for_child
if $stopped; then
	stopped_exit "during setup"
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
((${#findings[@]} == 0)) || exit 1
((${#timeouts[@]} == 0)) || exit 4
# libFuzzer exits 72 when SIGINT or SIGTERM interrupts it; a stop that came
# before libFuzzer installed its handlers ends it with 128 plus the signal.
if ((rc == 72)) || $stopped; then
	stopped_exit "while libFuzzer ran; see $log"
fi
setup_failed "libFuzzer exited $rc without an artifact; see $log"
