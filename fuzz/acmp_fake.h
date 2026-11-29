// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Fake ACMP ports and the record player shared by the two ACMP harnesses,
// fuzz_acmp.c (acmp_rx) and fuzz_acmp_adp.c (acmp_adp_rx).
//
// The fake entity has two interfaces, four sinks and four sources (fuzz_ops.h),
// and a clock that starts just before the 32-bit millisecond wrap. Its ports
// check every call: each interface argument is a configured interface, and the
// sink's own where a sink is named; each sink or source index is configured.
// Each sent frame is checked against the ACMPDU layout (IEEE 1722.1-2021
// Figure 8-1) and its addresses: to the ACMP multicast address (Table B.1),
// from the sending interface's own MAC. The player maps every record except a
// received frame onto the core's other inputs; each harness supplies its own
// receive function.
//
// Build, run and reproduce: docs/FUZZING.md.

#ifndef FUZZ_ACMP_FAKE_H
#define FUZZ_ACMP_FAKE_H

#include <stdbool.h>
#include <stdint.h>

#include "acmp.h"
#include "fuzz_ops.h"
#include "fuzz_record.h"

struct acmp_fake {
	uint32_t now_ms;
	bool send_refuses;
	bool locked;
	bool source_valid;
	bool timer_armed[FUZZ_ACMP_INTERFACES];
	uint32_t timer_at[FUZZ_ACMP_INTERFACES];
	// Every port and environment call, so fuzz_acmp.c can check that a
	// declined frame makes none (docs/PORTING.md, ACMP owed bound).
	unsigned port_calls;
	struct acmp_ports ports;
	struct acmp_env env;
	struct acmp_config cfg;
};

typedef void (*acmp_fake_receive_fn)(struct acmp *a, struct acmp_fake *fake, unsigned interface,
				     const struct fuzz_record *r);

// Fill the fake and initialise the core against it; aborts if init refuses.
void acmp_fake_start(struct acmp *a, struct acmp_fake *fake);

// Play one record, sending ACMP_OP_RX to receive, then check the invariants.
void acmp_fake_play(struct acmp *a, struct acmp_fake *fake, const struct fuzz_record *r,
		    acmp_fake_receive_fn receive);

#endif
