// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Fake ACMP ports and record player; the contract is in acmp_fake.h.

#include "acmp_fake.h"

#include <string.h>

#include "fuzz_ops.h"
#include "wire.h"

// Start 10 s before the 32-bit millisecond wrap, so that deadlines cross it.
#define FUZZ_ACMP_CLOCK_START UINT32_C(0xFFFFD8F0)
// One TIMER record advances the clock by its argument times this step.
#define FUZZ_ACMP_CLOCK_STEP_MS 8u
// A sink or source index past the configured ones, for the refusal paths.
#define FUZZ_ACMP_INDEX_SPAN 8u
#define FUZZ_ACMP_OTHER_CONTROLLER (FUZZ_CONTROLLER_ID + 1u)
// IEEE 1722.1-2021 Figure 8-1 field offsets within the ACMPDU.
#define ACMPDU_TALKER 20u
#define ACMPDU_LISTENER 28u

static struct acmp_fake *fake_of(void *ctx)
{
	struct acmp_fake *fake = ctx;
	fake->port_calls++;
	return fake;
}

static void check_sink(const struct acmp_fake *fake, unsigned interface, unsigned sink)
{
	FUZZ_REQUIRE(sink < fake->cfg.n_sinks, "port call names a configured sink");
	FUZZ_REQUIRE(interface == fake->cfg.sink_interface[sink], "port call names the sink's interface");
}

// IEEE 1722.1-2021 Figure 8-1 and Table 8-2: the core sends PROBE_TX_COMMAND
// as a listener and otherwise only responses, each naming this entity.
static void check_sent_acmpdu(const struct acmp_fake *fake, const uint8_t *frame)
{
	const uint8_t *pdu = frame + ACMP_HEADER_BYTES;
	uint8_t message_type = pdu[1] & 0x0Fu;
	bool command = message_type == ACMP_MSG_PROBE_TX_COMMAND;
	FUZZ_REQUIRE(wire_be16(frame + 12) == ACMP_ETHERTYPE, "sent ACMPDU has the AVTP EtherType");
	FUZZ_REQUIRE(pdu[0] == ACMP_SUBTYPE, "sent ACMPDU has the ACMP subtype");
	FUZZ_REQUIRE((wire_be16(pdu + 2) & 0x07FFu) == ACMP_CONTROL_DATA_LENGTH, "sent ACMPDU has length 44");
	FUZZ_REQUIRE(command || (message_type & 1u) != 0u, "sent ACMPDU is PROBE_TX_COMMAND or a response");
	FUZZ_REQUIRE(!command || wire_be64(pdu + ACMPDU_LISTENER) == fake->cfg.entity_id, "sent probe names this listener");
	FUZZ_REQUIRE(wire_be64(pdu + ACMPDU_TALKER) == fake->cfg.entity_id ||
		     wire_be64(pdu + ACMPDU_LISTENER) == fake->cfg.entity_id,
		     "sent ACMPDU names this entity as talker or listener");
}

static bool fake_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	struct acmp_fake *fake = fake_of(ctx);
	FUZZ_REQUIRE(interface < fake->cfg.n_interfaces, "ACMP sends on a configured interface");
	FUZZ_REQUIRE(len == ACMP_FRAME_BYTES, "ACMP sends 70-octet frames");
	check_sent_acmpdu(fake, frame);
	return !fake->send_refuses;
}

static uint32_t fake_now_ms(void *ctx)
{
	return fake_of(ctx)->now_ms;
}

static void fake_timer(void *ctx, unsigned interface, bool armed, uint32_t deadline_ms)
{
	struct acmp_fake *fake = fake_of(ctx);
	FUZZ_REQUIRE(interface < fake->cfg.n_interfaces, "ACMP arms a configured interface's timer");
	fake->timer_armed[interface] = armed;
	fake->timer_at[interface] = deadline_ms;
}

static void fake_gptp(void *ctx, unsigned interface, uint64_t *gm_id, uint8_t *domain)
{
	struct acmp_fake *fake = fake_of(ctx);
	FUZZ_REQUIRE(interface < fake->cfg.n_interfaces, "ACMP samples a configured interface's gPTP");
	*gm_id = FUZZ_GM_ID;
	*domain = FUZZ_GM_DOMAIN;
}

static uint32_t fake_seed(void *ctx)
{
	(void)fake_of(ctx);
	return 0x5eed0002u;
}

static void fake_admit(void *ctx, unsigned interface, unsigned sink, bool bound, uint64_t talker)
{
	(void)bound;
	(void)talker;
	check_sink(fake_of(ctx), interface, sink);
}

static void fake_publish(void *ctx, unsigned interface, unsigned sink, bool bound, bool started,
			 uint64_t stream_id, bool moved)
{
	(void)bound;
	(void)started;
	(void)stream_id;
	(void)moved;
	check_sink(fake_of(ctx), interface, sink);
}

static bool fake_locked(void *ctx, uint64_t *controller)
{
	struct acmp_fake *fake = fake_of(ctx);
	*controller = FUZZ_ACMP_OTHER_CONTROLLER;
	return fake->locked;
}

static void fake_source(void *ctx, unsigned index, struct acmp_source_state *out)
{
	struct acmp_fake *fake = fake_of(ctx);
	FUZZ_REQUIRE(index < fake->cfg.n_sources, "ACMP reads a configured source");
	out->dest_mac_valid = fake->source_valid;
	out->stream.stream_id = FUZZ_ENTITY_ID + index;
	out->stream.dest_mac = UINT64_C(0x91e0f0000000) + index;
	out->stream.vlan_id = 2u;
	out->asking_failed = !fake->source_valid;
}

static void fake_srp(void *ctx, unsigned sink, const struct acmp_stream *stream)
{
	struct acmp_fake *fake = fake_of(ctx);
	(void)stream;
	FUZZ_REQUIRE(sink < fake->cfg.n_sinks, "ACMP reserves for a configured sink");
}

static void fake_sink_event(void *ctx, unsigned sink)
{
	struct acmp_fake *fake = fake_of(ctx);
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
		cfg->mac[i] = FUZZ_ENTITY_MAC + i;
	}
	for (unsigned k = 0; k < FUZZ_ACMP_SINKS; ++k) {
		cfg->sink_interface[k] = (uint8_t)(k / 2u);
	}
	for (unsigned k = 0; k < FUZZ_ACMP_SOURCES; ++k) {
		cfg->source_interface[k] = (uint8_t)(k % 2u);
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

static void play_sink_event(struct acmp *a, unsigned op, uint8_t arg)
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
		(void)acmp_listener_registered(a, index % FUZZ_ACMP_INTERFACES, index, flag);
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
		play_sink_event(a, op, fuzz_arg(r));
	}
	check_invariants(a);
}
