// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// libFuzzer harness for the ADP receive path, adp_rx().
//
// Each input is a record sequence (fuzz_record.h, fuzz_ops.h) played against
// one advertising entity. The entity starts enabled, with its link up and its
// first ENTITY_AVAILABLE sent, so it is in the WAITING state where an
// ENTITY_DISCOVER restarts its delay (Milan v1.2 5.6.3.5.4). Records then
// deliver frames, timer expiries, polls, link and grandmaster changes, enable
// changes and send refusals in any order.
//
// Beyond the sanitizers, the fake ports check what the core sends: every frame
// is one 82-octet ADPDU from this entity (IEEE 1722.1-2021 Figure 6-1), and no
// call re-enters the core.
//
// Build, run and reproduce: docs/FUZZING.md.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adp.h"
#include "fuzz_ops.h"
#include "fuzz_record.h"
#include "wire.h"

#define FUZZ_ADP_INTERFACE 0u

struct adp_fake {
	bool link_up;
	bool send_refuses;
	bool timer_armed;
};

// IEEE 1722.1-2021 Figure 6-1 and 6.2.2: a responder only advertises or departs.
static void check_sent_adpdu(const uint8_t *frame)
{
	const uint8_t *pdu = frame + ADP_HEADER_BYTES;
	uint8_t message_type = pdu[1] & 0x0Fu;
	FUZZ_REQUIRE(wire_be16(frame + 12) == ADP_ETHERTYPE, "sent ADPDU has the AVTP EtherType");
	FUZZ_REQUIRE(pdu[0] == ADP_SUBTYPE, "sent ADPDU has the ADP subtype");
	FUZZ_REQUIRE(message_type == ADP_MSG_ENTITY_AVAILABLE || message_type == ADP_MSG_ENTITY_DEPARTING,
		     "sent ADPDU is ENTITY_AVAILABLE or ENTITY_DEPARTING");
	FUZZ_REQUIRE((wire_be16(pdu + 2) & 0x07FFu) == ADP_CONTROL_DATA_LENGTH, "sent ADPDU has length 56");
	FUZZ_REQUIRE(wire_be64(pdu + 4) == FUZZ_ENTITY_ID, "sent ADPDU names this entity");
}

static bool fake_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	struct adp_fake *fake = ctx;
	FUZZ_REQUIRE(interface == FUZZ_ADP_INTERFACE, "ADP sends on its own interface");
	FUZZ_REQUIRE(len == ADP_FRAME_BYTES, "ADP sends 82-octet frames");
	check_sent_adpdu(frame);
	return !fake->send_refuses;
}

static void fake_timer_start(void *ctx, unsigned interface, uint32_t delay_ms)
{
	struct adp_fake *fake = ctx;
	(void)interface;
	// Milan v1.2 Table 5.50: no ADP delay exceeds the advertise interval.
	FUZZ_REQUIRE(delay_ms <= ADP_ADVERTISE_MS, "ADP timer delay within the advertise interval");
	fake->timer_armed = true;
}

static void fake_timer_stop(void *ctx, unsigned interface)
{
	struct adp_fake *fake = ctx;
	(void)interface;
	fake->timer_armed = false;
}

static void fake_gptp(void *ctx, unsigned interface, uint64_t *gm_id, uint8_t *domain)
{
	(void)ctx;
	(void)interface;
	*gm_id = FUZZ_GM_ID;
	*domain = FUZZ_GM_DOMAIN;
}

static bool fake_link_up(void *ctx, unsigned interface)
{
	const struct adp_fake *fake = ctx;
	(void)interface;
	return fake->link_up;
}

static uint32_t fake_seed(void *ctx)
{
	(void)ctx;
	return 0x5eed0001u;
}

static const struct adp_entity entity = {
	.entity_id = FUZZ_ENTITY_ID,
	.entity_model_id = FUZZ_ENTITY_ID,
	.mac = FUZZ_ENTITY_MAC,
	.talker_stream_sources = 1u,
	.listener_stream_sinks = 1u,
};

// A port delivers an expiry only for a running timer (docs/PORTING.md).
static void expire_timer(struct adp *a, struct adp_fake *fake)
{
	if (fake->timer_armed) {
		fake->timer_armed = false;
		adp_timer_expired(a);
	}
}

static void receive(struct adp *a, const struct fuzz_record *r)
{
	uint8_t *frame = fuzz_frame_copy(r);
	adp_rx(a, frame, r->len);
	free(frame);
}

static void play(struct adp *a, struct adp_fake *fake, const struct fuzz_record *r)
{
	bool on = (fuzz_arg(r) & 1u) != 0u;
	switch (FUZZ_OP(r->op, ADP_OP_COUNT)) {
	case ADP_OP_RX:
		receive(a, r);
		break;
	case ADP_OP_TIMER:
		expire_timer(a, fake);
		break;
	case ADP_OP_POLL:
		(void)adp_poll(a);
		break;
	case ADP_OP_LINK:
		fake->link_up = on;
		adp_link_change(a, on);
		break;
	case ADP_OP_GM_CHANGE:
		adp_gm_change(a);
		break;
	case ADP_OP_ENABLE:
		adp_set_enable(a, on);
		break;
	case ADP_OP_SEND_REFUSES:
	default:
		fake->send_refuses = on;
		break;
	}
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	struct adp_fake fake = { .link_up = true };
	const struct adp_ports ports = {
		.ctx = &fake,
		.send = fake_send,
		.timer_start = fake_timer_start,
		.timer_stop = fake_timer_stop,
		.gptp = fake_gptp,
		.link_up = fake_link_up,
		.seed = fake_seed,
	};
	struct adp a;
	adp_init(&a, &entity, &ports, FUZZ_ADP_INTERFACE, 0u);
	adp_set_enable(&a, true);
	expire_timer(&a, &fake);
	struct fuzz_input in = { data, size };
	struct fuzz_record r;
	while (fuzz_next(&in, &r)) {
		play(&a, &fake, &r);
		FUZZ_REQUIRE(a.departing_owed <= ADP_DEPARTING_OWED_MAX, "owed departures within their bound");
	}
	FUZZ_REQUIRE(adp_reentry_count() == 0u, "no port call re-entered ADP");
	return 0;
}
