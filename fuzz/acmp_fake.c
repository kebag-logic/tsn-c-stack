// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Fake ACMP ports and record player; the contract is in acmp_fake.h.

#include "acmp_fake.h"

#include <string.h>

#include "fuzz_ops.h"
#include "pdu_layout.h"
#include "wire.h"

// Start 10 s before the 32-bit millisecond wrap, so that deadlines cross it.
#define FUZZ_ACMP_CLOCK_START UINT32_C(0xFFFFD8F0)
// Sink and source events draw their index from 0 to 7: 0 to 3 are configured,
// and 4 to 7 reach the refusal paths.
#define FUZZ_ACMP_INDEX_SPAN 8u
#define FUZZ_ACMP_OTHER_CONTROLLER (FUZZ_CONTROLLER_ID + 1u)
// Oracle values, spelled here rather than taken from acmp.h, so that a wrong
// constant in the core cannot also pass its own check.
// IEEE 1722.1-2021 Table B.1: the ACMP multicast destination.
#define ORACLE_ACMP_MULTICAST UINT64_C(0x91e0f0010000)
// IEEE 1722-2016 Table 6: the ACMP subtype.
#define ORACLE_ACMP_SUBTYPE 0xFCu
// IEEE 1722.1-2021 8.2.1 and Figure 8-1: a 56-octet ACMPDU after the 14-octet
// header; control_data_length counts the 44 octets after stream_id.
#define ORACLE_ACMP_CONTROL_DATA_LENGTH 44u
#define ORACLE_ACMP_FRAME_BYTES 70u
// IEEE 1722.1-2021 Table 8-2; Milan v1.2 5.5.2.2: the core's one command.
#define ORACLE_PROBE_TX_COMMAND 0u
// Each source's stream: destinations in the MAAP pool (IEEE 1722-2016 B.4),
// on VLAN 2, the IEEE 802.1Q default SR class VLAN.
#define FUZZ_STREAM_MAC_BASE UINT64_C(0x91e0f0000000)
#define FUZZ_STREAM_VLAN 2u

// Every port and environment callback enters here: it counts the call (see
// acmp_fake.h, port_calls) and returns the fake.
static struct acmp_fake *count_port_call(void *ctx)
{
	struct acmp_fake *fake = ctx;
	fake->port_calls++;
	return fake;
}

static void check_interface(const struct acmp_fake *fake, unsigned interface)
{
	FUZZ_REQUIRE(interface < fake->cfg.n_interfaces, "ACMP port call names a configured interface");
}

static void check_sink(const struct acmp_fake *fake, unsigned interface, unsigned sink)
{
	FUZZ_REQUIRE(sink < fake->cfg.n_sinks, "port call names a configured sink");
	FUZZ_REQUIRE(interface == fake->cfg.sink_interface[sink], "port call names the sink's interface");
}

// IEEE 1722.1-2021 8.2.1 and Table B.1: every ACMPDU goes to the ACMP
// multicast address, from the MAC of the interface that sends it.
static void check_sent_addresses(const struct acmp_fake *fake, unsigned interface, const uint8_t *frame)
{
	FUZZ_REQUIRE(layout_mac(frame + ETH_DESTINATION) == ORACLE_ACMP_MULTICAST,
		     "sent ACMPDU goes to the ACMP multicast address");
	FUZZ_REQUIRE(layout_mac(frame + ETH_SOURCE) == fake->cfg.mac[interface],
		     "sent ACMPDU comes from its interface's MAC");
	FUZZ_REQUIRE(wire_be16(frame + ETH_ETHERTYPE) == AVTP_ETHERTYPE, "sent ACMPDU has the AVTP EtherType");
}

// IEEE 1722.1-2021 Figure 8-1 and Table 8-2: the core sends PROBE_TX_COMMAND
// as a listener and otherwise only responses, each naming this entity.
static void check_sent_acmpdu(const struct acmp_fake *fake, const uint8_t *frame)
{
	const uint8_t *pdu = frame + ETH_HEADER_BYTES;
	uint8_t message_type = pdu[PDU_MESSAGE_TYPE] & 0x0Fu;
	bool command = message_type == ORACLE_PROBE_TX_COMMAND;
	uint64_t talker = wire_be64(pdu + ACMPDU_TALKER);
	uint64_t listener = wire_be64(pdu + ACMPDU_LISTENER);
	FUZZ_REQUIRE(pdu[PDU_SUBTYPE] == ORACLE_ACMP_SUBTYPE, "sent ACMPDU has the ACMP subtype");
	FUZZ_REQUIRE((wire_be16(pdu + PDU_STATUS_LENGTH) & PDU_LENGTH_MASK) == ORACLE_ACMP_CONTROL_DATA_LENGTH,
		     "sent ACMPDU has length 44");
	FUZZ_REQUIRE(command || (message_type & 1u) != 0u, "sent ACMPDU is PROBE_TX_COMMAND or a response");
	FUZZ_REQUIRE(!command || listener == fake->cfg.entity_id, "sent probe names this listener");
	FUZZ_REQUIRE(talker == fake->cfg.entity_id || listener == fake->cfg.entity_id,
		     "sent ACMPDU names this entity as talker or listener");
}

static bool fake_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	struct acmp_fake *fake = count_port_call(ctx);
	check_interface(fake, interface);
	FUZZ_REQUIRE(len == ORACLE_ACMP_FRAME_BYTES, "ACMP sends 70-octet frames");
	check_sent_addresses(fake, interface, frame);
	check_sent_acmpdu(fake, frame);
	return !fake->send_refuses;
}

static uint32_t fake_now_ms(void *ctx)
{
	return count_port_call(ctx)->now_ms;
}

static void fake_timer(void *ctx, unsigned interface, bool armed, uint32_t deadline_ms)
{
	struct acmp_fake *fake = count_port_call(ctx);
	check_interface(fake, interface);
	fake->timer_armed[interface] = armed;
	fake->timer_at[interface] = deadline_ms;
}

static void fake_gptp(void *ctx, unsigned interface, uint64_t *gm_id, uint8_t *domain)
{
	struct acmp_fake *fake = count_port_call(ctx);
	check_interface(fake, interface);
	*gm_id = FUZZ_GM_ID;
	*domain = FUZZ_GM_DOMAIN;
}

static uint32_t fake_seed(void *ctx)
{
	(void)count_port_call(ctx);
	return 0x5eed0002u;
}

static void fake_admit(void *ctx, unsigned interface, unsigned sink, bool bound, uint64_t talker)
{
	(void)bound;
	(void)talker;
	check_sink(count_port_call(ctx), interface, sink);
}

static void fake_publish(void *ctx, unsigned interface, unsigned sink, bool bound, bool started,
			 uint64_t stream_id, bool moved)
{
	(void)bound;
	(void)started;
	(void)stream_id;
	(void)moved;
	check_sink(count_port_call(ctx), interface, sink);
}

static bool fake_locked(void *ctx, uint64_t *controller)
{
	struct acmp_fake *fake = count_port_call(ctx);
	*controller = FUZZ_ACMP_OTHER_CONTROLLER;
	return fake->locked;
}

static void fake_source(void *ctx, unsigned index, struct acmp_source_state *out)
{
	struct acmp_fake *fake = count_port_call(ctx);
	FUZZ_REQUIRE(index < fake->cfg.n_sources, "ACMP reads a configured source");
	out->dest_mac_valid = fake->source_valid;
	out->stream.stream_id = FUZZ_ENTITY_ID + index;
	out->stream.dest_mac = FUZZ_STREAM_MAC_BASE + index;
	out->stream.vlan_id = FUZZ_STREAM_VLAN;
	out->asking_failed = !fake->source_valid;
}

static void fake_srp(void *ctx, unsigned sink, const struct acmp_stream *stream)
{
	struct acmp_fake *fake = count_port_call(ctx);
	(void)stream;
	FUZZ_REQUIRE(sink < fake->cfg.n_sinks, "ACMP reserves for a configured sink");
}

static void fake_sink_event(void *ctx, unsigned sink)
{
	struct acmp_fake *fake = count_port_call(ctx);
	FUZZ_REQUIRE(sink < fake->cfg.n_sinks, "ACMP reports a configured sink");
}

static void fill_config(struct acmp_config *cfg)
{
	memset(cfg, 0, sizeof *cfg);
	cfg->da_fresh_ms = 2000u;
	cfg->entity_id = FUZZ_ENTITY_ID;
	cfg->n_interfaces = FUZZ_ACMP_INTERFACES;
	cfg->n_sinks = FUZZ_ACMP_SINKS;
	cfg->n_sources = FUZZ_ACMP_SOURCES;
	for (unsigned i = 0; i < FUZZ_ACMP_INTERFACES; ++i) {
		cfg->mac[i] = FUZZ_ACMP_MAC(i);
	}
	for (unsigned k = 0; k < FUZZ_ACMP_SINKS; ++k) {
		cfg->sink_interface[k] = (uint8_t)FUZZ_SINK_INTERFACE(k);
	}
	for (unsigned k = 0; k < FUZZ_ACMP_SOURCES; ++k) {
		cfg->source_interface[k] = (uint8_t)FUZZ_SOURCE_INTERFACE(k);
	}
}

void acmp_fake_start(struct acmp *a, struct acmp_fake *fake)
{
	memset(fake, 0, sizeof *fake);
	fake->now_ms = FUZZ_ACMP_CLOCK_START;
	fake->source_valid = true;
	fake->ports = (struct acmp_ports){
		.ctx = fake, .send = fake_send, .now_ms = fake_now_ms, .timer = fake_timer, .gptp = fake_gptp,
		.seed = fake_seed, .admit = fake_admit, .publish = fake_publish,
	};
	fake->env = (struct acmp_env){
		.ctx = fake, .locked = fake_locked, .source = fake_source, .srp = fake_srp,
		.persist = fake_sink_event, .changed = fake_sink_event,
	};
	fill_config(&fake->cfg);
	FUZZ_REQUIRE(acmp_init(a, &fake->cfg, &fake->ports, &fake->env), "ACMP accepts the fake configuration");
	acmp_open(a);
}

// A port delivers an expiry once the clock reaches the armed deadline.
static void advance_clock(struct acmp *a, struct acmp_fake *fake, unsigned interface, uint8_t steps)
{
	fake->now_ms += (uint32_t)steps * FUZZ_ACMP_CLOCK_STEP_MS;
	if (interface < FUZZ_ACMP_INTERFACES && fake->timer_armed[interface] &&
	    (int32_t)(fake->now_ms - fake->timer_at[interface]) >= 0) {
		fake->timer_armed[interface] = false;
		acmp_timer_expired(a, interface);
	}
}

// Milan v1.2 Table 5.28: a sink is UNBOUND exactly when it holds no binding.
static void check_invariants(const struct acmp *a)
{
	FUZZ_REQUIRE(a->reentries == 0u, "no port call re-entered ACMP");
	FUZZ_REQUIRE(a->owed_count <= ACMP_OWED_MAX, "owed frames within ACMP_OWED_MAX");
	for (unsigned k = 0; k < a->cfg.n_sinks; ++k) {
		const struct acmp_sink *s = &a->sinks[k];
		FUZZ_REQUIRE(s->state <= ACMP_SETTLED_RSV_OK, "sink state is a Table 5.28 state");
		FUZZ_REQUIRE(s->bound == (s->state != ACMP_UNBOUND), "sink is UNBOUND exactly when unbound");
	}
}

static void play_indexed_event(struct acmp *a, unsigned op, uint8_t arg)
{
	unsigned index = arg % FUZZ_ACMP_INDEX_SPAN;
	bool flag = (arg & 0x80u) != 0u;
	if (op == ACMP_OP_TK_REGISTERED) {
		acmp_tk_registered(a, index, flag);
	} else if (op == ACMP_OP_TK_UNREGISTERED) {
		acmp_tk_unregistered(a, index);
	} else if (op == ACMP_OP_TK_KIND) {
		acmp_tk_kind_changed(a, index, flag);
	} else if (op == ACMP_OP_STARTED) {
		(void)acmp_set_started(a, index, flag);
	} else if (op == ACMP_OP_LISTENER_REGISTERED) {
		(void)acmp_listener_registered(a, FUZZ_SOURCE_INTERFACE(index), index, flag);
	} else {
		(void)acmp_declaring(a, index);
	}
}

void acmp_fake_play(struct acmp *a, struct acmp_fake *fake, const struct fuzz_record *r,
		    acmp_fake_receive_fn receive)
{
	unsigned op = FUZZ_OP(r->op, ACMP_OP_COUNT);
	unsigned interface = FUZZ_INTERFACE(r->op);
	bool on = (fuzz_arg(r) & 1u) != 0u;
	if (op == ACMP_OP_RX) {
		receive(a, fake, interface, r);
	} else if (op == ACMP_OP_TIMER) {
		advance_clock(a, fake, interface, fuzz_arg(r));
	} else if (op == ACMP_OP_POLL) {
		(void)acmp_poll(a);
	} else if (op == ACMP_OP_SEND_REFUSES) {
		fake->send_refuses = on;
	} else if (op == ACMP_OP_LOCK) {
		fake->locked = on;
	} else if (op == ACMP_OP_SOURCE_VALID) {
		fake->source_valid = on;
	} else {
		play_indexed_event(a, op, fuzz_arg(r));
	}
	check_invariants(a);
}
