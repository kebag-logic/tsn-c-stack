// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// libFuzzer harness for ACMP's ADP receive path, acmp_adp_rx(), which tracks
// each bound talker's advertisements (Milan v1.2 5.6.4).
//
// Before the records play, every sink of the fake entity (acmp_fake.h) is
// bound to its own talker, FUZZ_TALKER_ID(sink), by a well-formed BIND_RX
// command, and the setup checks that each sink is bound and its discovery
// runs. Each input is then a record sequence (fuzz_record.h, fuzz_ops.h): a
// receive record's payload goes to acmp_adp_rx() on the interface its high
// nibble names, and the other records play the shared player's other inputs
// (acmp_fake.h): timer expiries, polls, send refusals, locks, source validity,
// SRP and stream-start events, so ENTITY_AVAILABLE and ENTITY_DEPARTING meet
// sinks in every probing state.
//
// The checks are the fake ports' and the sink invariants of acmp_fake.h;
// the owed-bound check of fuzz_acmp.c applies to acmp_rx() only.
//
// Build, run and reproduce: docs/FUZZING.md.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "acmp.h"
#include "acmp_fake.h"
#include "acmp_frame.h"
#include "fuzz_ops.h"
#include "fuzz_record.h"

// Milan v1.2 5.5.3.5.3 and 5.6.4: the bind leaves the sink bound to its
// talker with discovery running, so the records' ADPDUs have a sink to reach.
static void check_bound(const struct acmp *a, unsigned sink)
{
	const struct acmp_sink *s = &a->sinks[sink];
	FUZZ_REQUIRE(s->bound, "setup bind binds the sink");
	FUZZ_REQUIRE(s->binding.talker_entity_id == FUZZ_TALKER_ID(sink), "setup bind names the sink's talker");
	FUZZ_REQUIRE(s->disc_running, "setup bind starts discovery");
}

static void bind_sink(struct acmp *a, const struct acmp_fake *fake, unsigned sink)
{
	const struct acmp_fields bind = {
		.message_type = ACMP_MSG_BIND_RX_COMMAND,
		.controller = FUZZ_CONTROLLER_ID,
		.talker = FUZZ_TALKER_ID(sink),
		.listener = FUZZ_ENTITY_ID,
		.listener_uid = (uint16_t)sink,
		.sequence_id = (uint16_t)sink,
	};
	uint8_t frame[ACMP_FRAME_BYTES];
	acmp_frame_build(&bind, FUZZ_PEER_MAC, frame);
	FUZZ_REQUIRE(acmp_rx(a, fake->cfg.sink_interface[sink], frame, sizeof frame), "setup bind accepted");
	check_bound(a, sink);
}

static void receive(struct acmp *a, struct acmp_fake *fake, unsigned interface, const struct fuzz_record *r)
{
	(void)fake;
	uint8_t *frame = fuzz_frame_copy(r);
	acmp_adp_rx(a, interface, frame, r->len);
	free(frame);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct acmp a;
	struct acmp_fake fake;
	acmp_fake_start(&a, &fake);
	for (unsigned sink = 0; sink < FUZZ_ACMP_SINKS; ++sink) {
		bind_sink(&a, &fake, sink);
	}
	struct fuzz_input in = { data, size };
	struct fuzz_record r;
	while (fuzz_next(&in, &r)) {
		acmp_fake_play(&a, &fake, &r, receive);
	}
	return 0;
}
