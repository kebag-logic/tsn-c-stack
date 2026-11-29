// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// libFuzzer harness for the MAAP receive path, maap_rx() (IEEE 1722-2016
// Annex B).
//
// Each input is a record sequence (fuzz_record.h, fuzz_ops.h) played against
// one MAAP instance acquiring eight addresses. The instance starts probing a
// random range. Records then deliver frames, timer expiries, polls, port
// operational changes, send refusals, and release or restart requests, so
// PROBE, DEFEND and ANNOUNCE frames meet it in every state of Table B.7.
//
// Beyond the sanitizers, the fake ports check what the core sends and
// publishes: every frame is one 60-octet MAAPDU, a PROBE or ANNOUNCE requests
// a range in the MAAP pool (B.4, Table B.9), a DEFEND names as conflicting
// only addresses this instance holds, and every published range lies in the
// pool.
//
// Build, run and reproduce: docs/FUZZING.md.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fuzz_ops.h"
#include "fuzz_record.h"
#include "maap.h"
#include "wire.h"

#define FUZZ_MAAP_INTERFACE 0u
// IEEE 1722-2016 Figure B.1 field offsets in the untagged frame.
#define MAAP_O_REQUESTED 26u
#define MAAP_O_REQUESTED_COUNT 32u
#define MAAP_O_CONFLICT 34u
#define MAAP_O_CONFLICT_COUNT 40u

struct maap_fake {
	const struct maap *m;
	bool send_refuses;
	bool timer_armed;
};

static bool in_pool(uint64_t base, uint64_t count)
{
	return base >= MAAP_POOL_BASE && base + count <= MAAP_POOL_BASE + MAAP_POOL_SIZE;
}

static uint64_t mac_at(const uint8_t *p)
{
	return ((uint64_t)wire_be32(p) << 16) | wire_be16(p + 4);
}

// IEEE 1722-2016 Annex B: a DEFEND reports as conflicting only addresses held.
static void check_defend(const struct maap_fake *fake, const uint8_t *frame)
{
	uint64_t start = mac_at(frame + MAAP_O_CONFLICT);
	uint16_t count = wire_be16(frame + MAAP_O_CONFLICT_COUNT);
	FUZZ_REQUIRE(count != 0u, "DEFEND reports a conflicting address");
	FUZZ_REQUIRE(start >= fake->m->base && start + count <= fake->m->base + fake->m->count,
		     "DEFEND reports only addresses this instance holds");
}

static void check_sent_maapdu(const struct maap_fake *fake, const uint8_t *frame)
{
	uint8_t message_type = frame[15] & 0x0Fu;
	FUZZ_REQUIRE(wire_be16(frame + 12) == 0x22f0u, "sent MAAPDU has the AVTP EtherType");
	FUZZ_REQUIRE(frame[14] == 0xfeu, "sent MAAPDU has the MAAP subtype");
	FUZZ_REQUIRE(message_type >= MAAP_MSG_PROBE && message_type <= MAAP_MSG_ANNOUNCE,
		     "sent MAAPDU is PROBE, DEFEND or ANNOUNCE");
	FUZZ_REQUIRE((wire_be16(frame + 16) & 0x7FFu) == 16u, "sent MAAPDU has control_data_length 16");
	if (message_type == MAAP_MSG_DEFEND) {
		check_defend(fake, frame);
		return;
	}
	// A DEFEND echoes the peer's requested range; PROBE and ANNOUNCE name ours.
	FUZZ_REQUIRE(in_pool(mac_at(frame + MAAP_O_REQUESTED), wire_be16(frame + MAAP_O_REQUESTED_COUNT)),
		     "sent PROBE or ANNOUNCE requests a range in the pool");
}

static bool fake_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	struct maap_fake *fake = ctx;
	FUZZ_REQUIRE(interface == FUZZ_MAAP_INTERFACE, "MAAP sends on its own interface");
	FUZZ_REQUIRE(len == MAAP_FRAME_BYTES, "MAAP sends 60-octet frames");
	check_sent_maapdu(fake, frame);
	return !fake->send_refuses;
}

// IEEE 1722-2016 B.3.4: probe and announce delays lie in their windows.
static void fake_timer_start(void *ctx, unsigned interface, uint32_t delay_ms)
{
	struct maap_fake *fake = ctx;
	(void)interface;
	bool probe = delay_ms >= MAAP_PROBE_BASE_MS && delay_ms <= MAAP_PROBE_BASE_MS + MAAP_PROBE_VARIATION_MS;
	bool announce = delay_ms >= MAAP_ANNOUNCE_BASE_MS &&
			delay_ms <= MAAP_ANNOUNCE_BASE_MS + MAAP_ANNOUNCE_VARIATION_MS;
	FUZZ_REQUIRE(probe || announce, "MAAP timer delay in the probe or announce window");
	fake->timer_armed = true;
}

static void fake_timer_stop(void *ctx, unsigned interface)
{
	struct maap_fake *fake = ctx;
	(void)interface;
	fake->timer_armed = false;
}

static void fake_range(void *ctx, unsigned interface, uint64_t base, uint16_t count, bool valid)
{
	(void)ctx;
	(void)interface;
	(void)valid;
	FUZZ_REQUIRE(count == 0u || in_pool(base, count), "published range lies in the pool");
}

static uint32_t fake_clock(void *ctx)
{
	(void)ctx;
	return FUZZ_MAAP_CLOCK;
}

static void expire_timer(struct maap *m, struct maap_fake *fake)
{
	if (fake->timer_armed) {
		fake->timer_armed = false;
		maap_timer_expired(m);
	}
}

static void receive(struct maap *m, const struct fuzz_record *r)
{
	uint8_t *frame = fuzz_frame_copy(r);
	maap_rx(m, frame, r->len);
	free(frame);
}

// Release, or begin again with no preference or with one inside the pool.
static void restart(struct maap *m, uint8_t arg)
{
	if ((arg & 1u) != 0u) {
		maap_release(m);
		return;
	}
	uint64_t preferred = (arg & 2u) != 0u ? MAAP_POOL_BASE + (uint64_t)(arg >> 2) * 0x100u : 0u;
	(void)maap_begin(m, preferred);
}

static void play(struct maap *m, struct maap_fake *fake, const struct fuzz_record *r)
{
	bool on = (fuzz_arg(r) & 1u) != 0u;
	switch (FUZZ_OP(r->op, MAAP_OP_COUNT)) {
	case MAAP_OP_RX:
		receive(m, r);
		break;
	case MAAP_OP_TIMER:
		expire_timer(m, fake);
		break;
	case MAAP_OP_POLL:
		(void)maap_poll(m);
		break;
	case MAAP_OP_OPERATIONAL:
		maap_port_operational(m, on);
		break;
	case MAAP_OP_SEND_REFUSES:
		fake->send_refuses = on;
		break;
	case MAAP_OP_RESTART:
	default:
		restart(m, fuzz_arg(r));
		break;
	}
}

static void check_invariants(const struct maap *m)
{
	FUZZ_REQUIRE(m->reentries == 0u, "no port call re-entered MAAP");
	FUZZ_REQUIRE(m->queued <= MAAP_QUEUE_FRAMES, "queued frames within MAAP_QUEUE_FRAMES");
	FUZZ_REQUIRE(m->state == MAAP_INITIAL || in_pool(m->base, m->count), "held range lies in the pool");
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct maap m;
	struct maap_fake fake = { .m = &m };
	const struct maap_ports ports = {
		.ctx = &fake,
		.send = fake_send,
		.timer_start = fake_timer_start,
		.timer_stop = fake_timer_stop,
		.range = fake_range,
		.clock = fake_clock,
	};
	FUZZ_REQUIRE(maap_init(&m, &ports, FUZZ_MAAP_INTERFACE, FUZZ_ENTITY_MAC, FUZZ_MAAP_COUNT),
		     "MAAP accepts the fake configuration");
	(void)maap_begin(&m, 0u);
	struct fuzz_input in = { data, size };
	struct fuzz_record r;
	while (fuzz_next(&in, &r)) {
		play(&m, &fake, &r);
		check_invariants(&m);
	}
	return 0;
}
