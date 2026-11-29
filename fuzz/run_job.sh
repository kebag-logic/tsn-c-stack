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
# FUZZ_WORK/artifacts/HARNESS/ as SEED-START-PID-KIND-HASH, its own run name
# first, so that each run counts only its own findings.
#
# Exit status (docs/FUZZING.md, Run), from this run's artifacts alone:
#   0  the time ended without a finding
#   1  a finding: a crash, leak, sanitizer report, broken invariant or OOM
#   2  usage error
#   3  setup failure (build, seeds, or libFuzzer stopped with no artifact)
#   4  only a timeout: replay the input alone to tell a hang from host load
#   5  libFuzzer was interrupted by a signal, with no artifact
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

set +e
(set -e; prepare) 9>"$work/build.lock"
status=$?
set -e
((status == 0)) || setup_failed "build or seeding of $harness, status $status"

# The run's name prefixes its artifacts, so the run is classified by the
# inputs it wrote, not by libFuzzer's exit status alone or by another job's.
run=$seed-$(date +%s)-$$
printf '=== %s run_job.sh %s seed %s for %s s, artifacts %s-*\n' "$(date -Iseconds)" "$harness" "$seed" "$seconds" \
	"$run" >>"$log"

# A smaller allocator quarantine keeps many concurrent jobs within memory.
# Inputs run in milliseconds; the 25 s timeout allows for a loaded host.
export ASAN_OPTIONS=${ASAN_OPTIONS:-quarantine_size_mb=64:detect_leaks=1}
rc=0
"$build/fuzz_$harness" -seed="$seed" -max_total_time="$seconds" -timeout=25 -rss_limit_mb=2048 \
	-dict="$source_dir/avtp_control.dict" -artifact_prefix="$artifacts/$run-" "$corpus" >>"$log" 2>&1 || rc=$?

((rc == 0)) && exit 0
findings=("$artifacts/$run-"crash-* "$artifacts/$run-"leak-* "$artifacts/$run-"oom-*)
timeouts=("$artifacts/$run-"timeout-*)
((${#findings[@]} == 0)) || exit 1
((${#timeouts[@]} == 0)) || exit 4
# libFuzzer's -interrupt_exitcode: SIGINT or SIGTERM stopped it.
if ((rc == 72)); then
	echo "$0: libFuzzer was interrupted, with no artifact; see $log" >&2
	exit 5
fi
setup_failed "libFuzzer exited $rc without an artifact; see $log"
