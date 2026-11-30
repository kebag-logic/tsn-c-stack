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
// Beyond the sanitizers, the fake ports check every call the core makes: each
// names the instance's one interface; every sent frame is one 60-octet MAAPDU
// of maap_version 1 (B.2.3) from the instance's MAC; a PROBE or ANNOUNCE goes
// to the MAAP multicast address and requests a range in the pool (B.4, Tables
// B.9 and B.10); a DEFEND goes to a prober that was heard and names as
// conflicting only addresses this instance holds; each timer delay lies in the
// probe window while probes remain and in the announce window after (B.3.4,
// Table B.8); and every published range lies in the pool.
//
// Build, run and reproduce: docs/FUZZING.md.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fuzz_ops.h"
#include "fuzz_record.h"
#include "maap.h"
#include "pdu_layout.h"
#include "wire.h"

// Oracle values, spelled here rather than taken from maap.h, so that a wrong
// constant in the core cannot also pass its own check.
// IEEE 1722-2016 B.4, Tables B.9 and B.10: the pool and the MAAP multicast.
#define ORACLE_POOL_BASE UINT64_C(0x91e0f0000000)
#define ORACLE_POOL_SIZE 0xfe00u
#define ORACLE_MAAP_MULTICAST UINT64_C(0x91e0f000ff00)
// IEEE 1722-2016 B.3.4 and Table B.8: the probe and announce windows.
#define ORACLE_PROBE_BASE_MS 500u
#define ORACLE_PROBE_VARIATION_MS 100u
#define ORACLE_ANNOUNCE_BASE_MS 30000u
#define ORACLE_ANNOUNCE_VARIATION_MS 2000u
// IEEE 1722-2016 B.2: the three message types.
#define ORACLE_MAAP_PROBE 1u
#define ORACLE_MAAP_DEFEND 2u
#define ORACLE_MAAP_ANNOUNCE 3u
// IEEE 1722-2016 Figure B.1 and docs/PORTING.md, frames and buffers: the
// 42-octet MAAP frame, padded to 60 octets.
#define ORACLE_MAAP_FRAME_BYTES 60u
// Distinct peer addresses remembered per input; past it, DEFEND destinations
// are no longer matched against the peers seen.
#define FUZZ_MAAP_PEERS 64u

struct maap_fake {
	const struct maap *m;
	bool send_refuses;
	bool timer_armed;
	uint64_t peers[FUZZ_MAAP_PEERS];
	unsigned n_peers;
	bool peers_overflowed;
};

static bool in_pool(uint64_t base, uint64_t count)
{
	return base >= ORACLE_POOL_BASE && base + count <= ORACLE_POOL_BASE + ORACLE_POOL_SIZE;
}

static void check_interface(unsigned interface)
{
	FUZZ_REQUIRE(interface == FUZZ_MAAP_INTERFACE, "MAAP port call names its own interface");
}

static bool peer_seen(const struct maap_fake *fake, uint64_t mac)
{
	for (unsigned i = 0; i < fake->n_peers; ++i) {
		if (fake->peers[i] == mac) {
			return true;
		}
	}
	return false;
}

static void remember_peer(struct maap_fake *fake, const uint8_t *frame, size_t len)
{
	if (len < ETH_SOURCE + 6u) {
		return;
	}
	uint64_t mac = layout_mac(frame + ETH_SOURCE);
	if (peer_seen(fake, mac)) {
		return;
	}
	if (fake->n_peers == FUZZ_MAAP_PEERS) {
		fake->peers_overflowed = true;
		return;
	}
	fake->peers[fake->n_peers++] = mac;
}

// IEEE 1722-2016 Annex B: a DEFEND answers the prober whose request conflicts,
// and reports as conflicting only addresses this instance holds.
static void check_defend(const struct maap_fake *fake, const uint8_t *frame)
{
	const uint8_t *pdu = frame + ETH_HEADER_BYTES;
	uint64_t destination = layout_mac(frame + ETH_DESTINATION);
	uint64_t start = layout_mac(pdu + MAAPDU_CONFLICT);
	uint16_t count = wire_be16(pdu + MAAPDU_CONFLICT_COUNT);
	FUZZ_REQUIRE(fake->peers_overflowed || peer_seen(fake, destination), "DEFEND goes to a prober that was heard");
	FUZZ_REQUIRE(count != 0u, "DEFEND reports a conflicting address");
	FUZZ_REQUIRE(start >= fake->m->base && start + count <= fake->m->base + fake->m->count,
		     "DEFEND reports only addresses this instance holds");
}

// IEEE 1722-2016 B.4 and Table B.10: PROBE and ANNOUNCE go to the MAAP
// multicast address and request a range in the pool.
static void check_request(const uint8_t *frame)
{
	const uint8_t *pdu = frame + ETH_HEADER_BYTES;
	FUZZ_REQUIRE(layout_mac(frame + ETH_DESTINATION) == ORACLE_MAAP_MULTICAST,
		     "sent PROBE or ANNOUNCE goes to the MAAP multicast address");
	FUZZ_REQUIRE(in_pool(layout_mac(pdu + MAAPDU_REQUESTED), wire_be16(pdu + MAAPDU_REQUESTED_COUNT)),
		     "sent PROBE or ANNOUNCE requests a range in the pool");
}

static void check_sent_maapdu(const struct maap_fake *fake, const uint8_t *frame)
{
	const uint8_t *pdu = frame + ETH_HEADER_BYTES;
	uint8_t message_type = pdu[PDU_MESSAGE_TYPE] & 0x0Fu;
	FUZZ_REQUIRE(layout_mac(frame + ETH_SOURCE) == FUZZ_ENTITY_MAC, "sent MAAPDU comes from the instance's MAC");
	FUZZ_REQUIRE(wire_be16(frame + ETH_ETHERTYPE) == AVTP_ETHERTYPE, "sent MAAPDU has the AVTP EtherType");
	FUZZ_REQUIRE(pdu[PDU_SUBTYPE] == MAAP_SUBTYPE, "sent MAAPDU has the MAAP subtype");
	FUZZ_REQUIRE(message_type >= ORACLE_MAAP_PROBE && message_type <= ORACLE_MAAP_ANNOUNCE,
		     "sent MAAPDU is PROBE, DEFEND or ANNOUNCE");
	FUZZ_REQUIRE(wire_be16(pdu + PDU_STATUS_LENGTH) == MAAP_VERSION_LENGTH,
		     "sent MAAPDU has maap_version 1 and control_data_length 16");
	if (message_type == ORACLE_MAAP_DEFEND) {
		check_defend(fake, frame);
	} else {
		check_request(frame);
	}
}

static bool fake_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	struct maap_fake *fake = ctx;
	check_interface(interface);
	FUZZ_REQUIRE(len == ORACLE_MAAP_FRAME_BYTES, "MAAP sends 60-octet frames");
	check_sent_maapdu(fake, frame);
	return !fake->send_refuses;
}

// IEEE 1722-2016 B.3.4: while probes remain to be sent (probe_count, B.3.6.3)
// the timer waits a probe interval; once they are all sent, an announce one.
static void fake_timer_start(void *ctx, unsigned interface, uint32_t delay_ms)
{
	struct maap_fake *fake = ctx;
	check_interface(interface);
	if (fake->m->probe_count != 0u) {
		FUZZ_REQUIRE(delay_ms >= ORACLE_PROBE_BASE_MS &&
			     delay_ms <= ORACLE_PROBE_BASE_MS + ORACLE_PROBE_VARIATION_MS,
			     "MAAP probing waits in the probe window");
	} else {
		FUZZ_REQUIRE(delay_ms >= ORACLE_ANNOUNCE_BASE_MS &&
			     delay_ms <= ORACLE_ANNOUNCE_BASE_MS + ORACLE_ANNOUNCE_VARIATION_MS,
			     "MAAP defending waits in the announce window");
	}
	fake->timer_armed = true;
}

static void fake_timer_stop(void *ctx, unsigned interface)
{
	struct maap_fake *fake = ctx;
	check_interface(interface);
	fake->timer_armed = false;
}

static void fake_range(void *ctx, unsigned interface, uint64_t base, uint16_t count, bool valid)
{
	(void)ctx;
	(void)valid;
	check_interface(interface);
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

static void receive(struct maap *m, struct maap_fake *fake, const struct fuzz_record *r)
{
	uint8_t *frame = fuzz_frame_copy(r);
	remember_peer(fake, frame, r->len);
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
		receive(m, fake, r);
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
