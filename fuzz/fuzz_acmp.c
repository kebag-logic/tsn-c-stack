// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// libFuzzer harness for the ACMP receive path, acmp_rx().
//
// Each input is a record sequence (fuzz_record.h, fuzz_ops.h) played against
// the fake entity of acmp_fake.h, which is both a listener and a talker. A
// receive record's high nibble names the receiving interface, including ones
// the entity does not have. Records also expire timers, poll owed frames,
// refuse sends, lock the entity, and deliver SRP and stream-start events, so
// commands meet sinks in every state of Milan v1.2 Table 5.28.
//
// Beyond the sanitizers and the fake ports' checks, each receive checks the
// owed-bound contract (docs/PORTING.md, ACMP owed bound): a core that reports
// itself ready accepts the frame, and a declined frame calls no port.
//
// Build, run and reproduce: docs/FUZZING.md.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "acmp.h"
#include "acmp_fake.h"
#include "fuzz_record.h"

static void receive(struct acmp *a, struct acmp_fake *fake, unsigned interface, const struct fuzz_record *r)
{
	uint8_t *frame = fuzz_frame_copy(r);
	bool ready = acmp_rx_ready(a);
	unsigned calls = fake->port_calls;
	bool accepted = acmp_rx(a, interface, frame, r->len);
	free(frame);
	FUZZ_REQUIRE(accepted || !ready, "a ready ACMP accepts every frame");
	FUZZ_REQUIRE(accepted || calls == fake->port_calls, "a declined frame calls no port");
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct acmp a;
	struct acmp_fake fake;
	acmp_fake_start(&a, &fake);
	struct fuzz_input in = { data, size };
	struct fuzz_record r;
	while (fuzz_next(&in, &r)) {
		acmp_fake_play(&a, &fake, &r, receive);
	}
	return 0;
}
