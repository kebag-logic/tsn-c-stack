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
// Beyond the sanitizers, the fake ports check every call the core makes: each
// names the entity's one interface; every sent frame is one 82-octet ADPDU
// from this entity (IEEE 1722.1-2021 Figure 6-1), to the ADP multicast address
// from the entity's MAC; each timer delay lies in its own kind's window (Milan
// v1.2 Table 5.50 and 5.6.3.5.2); and no call re-enters the core.
//
// Build, run and reproduce: docs/FUZZING.md.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adp.h"
#include "fuzz_ops.h"
#include "fuzz_record.h"
#include "pdu_layout.h"
#include "wire.h"

// Oracle values, spelled here rather than taken from adp.h, so that a wrong
// constant in the core cannot also pass its own check.
// IEEE 1722.1-2021 Table B.1: the ADP multicast destination.
#define ORACLE_ADP_MULTICAST UINT64_C(0x91e0f0010000)
// IEEE 1722.1-2021 6.2.2.1 and 6.2.2.6: the subtype and control_data_length.
#define ORACLE_ADP_SUBTYPE 0xFAu
#define ORACLE_ADP_CONTROL_DATA_LENGTH 56u
// IEEE 1722.1-2021 Figure 6-1: a 68-octet ADPDU after the 14-octet header.
#define ORACLE_ADP_FRAME_BYTES 82u
// IEEE 1722.1-2021 Table 6-1: the two message types a responder sends.
#define ORACLE_ENTITY_AVAILABLE 0u
#define ORACLE_ENTITY_DEPARTING 1u
// Milan v1.2 Table 5.50: the advertise interval, and the largest random
// delay before an advertisement.
#define ORACLE_ADVERTISE_MS 5000u
#define ORACLE_DELAY_MAX_MS 4000u
// Milan v1.2 5.6.3.5.2: the largest random delay after the entity starts.
#define ORACLE_STARTUP_DELAY_MAX_MS 2000u

struct adp_fake {
	const struct adp *a;
	bool link_up;
	bool send_refuses;
	bool timer_armed;
};

static void check_interface(unsigned interface)
{
	FUZZ_REQUIRE(interface == FUZZ_ADP_INTERFACE, "ADP port call names its own interface");
}

// IEEE 1722.1-2021 Table B.1: advertisements go to the ADP
// multicast address, from the entity's own MAC.
static void check_sent_addresses(const uint8_t *frame)
{
	FUZZ_REQUIRE(layout_mac(frame + ETH_DESTINATION) == ORACLE_ADP_MULTICAST,
		     "sent ADPDU goes to the ADP multicast address");
	FUZZ_REQUIRE(layout_mac(frame + ETH_SOURCE) == FUZZ_ENTITY_MAC, "sent ADPDU comes from the entity's MAC");
	FUZZ_REQUIRE(wire_be16(frame + ETH_ETHERTYPE) == AVTP_ETHERTYPE, "sent ADPDU has the AVTP EtherType");
}

// IEEE 1722.1-2021 Figure 6-1 and 6.2.2: a responder only advertises or departs.
static void check_sent_adpdu(const uint8_t *frame)
{
	const uint8_t *pdu = frame + ETH_HEADER_BYTES;
	uint8_t message_type = pdu[PDU_MESSAGE_TYPE] & 0x0Fu;
	FUZZ_REQUIRE(pdu[PDU_SUBTYPE] == ORACLE_ADP_SUBTYPE, "sent ADPDU has the ADP subtype");
	FUZZ_REQUIRE(message_type == ORACLE_ENTITY_AVAILABLE || message_type == ORACLE_ENTITY_DEPARTING,
		     "sent ADPDU is ENTITY_AVAILABLE or ENTITY_DEPARTING");
	FUZZ_REQUIRE((wire_be16(pdu + PDU_STATUS_LENGTH) & PDU_LENGTH_MASK) == ORACLE_ADP_CONTROL_DATA_LENGTH,
		     "sent ADPDU has length 56");
	FUZZ_REQUIRE(wire_be64(pdu + ADPDU_ENTITY_ID) == FUZZ_ENTITY_ID, "sent ADPDU names this entity");
}

static bool fake_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	struct adp_fake *fake = ctx;
	check_interface(interface);
	FUZZ_REQUIRE(len == ORACLE_ADP_FRAME_BYTES, "ADP sends 82-octet frames");
	check_sent_addresses(frame);
	check_sent_adpdu(frame);
	return !fake->send_refuses;
}

// The core names the timer it arms (a->timer) and, for a delay, the kind of
// draw (a->last_draw) before calling the port; each kind has its own window.
static void check_delay(const struct adp *a, uint32_t delay_ms)
{
	if (a->timer == ADP_TIMER_ADVERTISE) {
		FUZZ_REQUIRE(delay_ms == ORACLE_ADVERTISE_MS, "ADP advertises every 5 s (Milan v1.2 Table 5.50)");
	} else if (a->last_draw == ADP_DRAW_STARTUP) {
		FUZZ_REQUIRE(delay_ms <= ORACLE_STARTUP_DELAY_MAX_MS,
			     "ADP startup delay at most 2 s (Milan v1.2 5.6.3.5.2)");
	} else {
		FUZZ_REQUIRE(delay_ms <= ORACLE_DELAY_MAX_MS, "ADP delay at most 4 s (Milan v1.2 Table 5.50)");
	}
}

static void fake_timer_start(void *ctx, unsigned interface, uint32_t delay_ms)
{
	struct adp_fake *fake = ctx;
	check_interface(interface);
	check_delay(fake->a, delay_ms);
	fake->timer_armed = true;
}

static void fake_timer_stop(void *ctx, unsigned interface)
{
	struct adp_fake *fake = ctx;
	check_interface(interface);
	fake->timer_armed = false;
}

static void fake_gptp(void *ctx, unsigned interface, uint64_t *gm_id, uint8_t *domain)
{
	(void)ctx;
	check_interface(interface);
	*gm_id = FUZZ_GM_ID;
	*domain = FUZZ_GM_DOMAIN;
}

static bool fake_link_up(void *ctx, unsigned interface)
{
	const struct adp_fake *fake = ctx;
	check_interface(interface);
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
	struct adp a;
	struct adp_fake fake = { .a = &a, .link_up = true };
	const struct adp_ports ports = {
		.ctx = &fake,
		.send = fake_send,
		.timer_start = fake_timer_start,
		.timer_stop = fake_timer_stop,
		.gptp = fake_gptp,
		.link_up = fake_link_up,
		.seed = fake_seed,
	};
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
