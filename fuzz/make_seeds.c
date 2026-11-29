// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Write the seed corpora of the receive-path harnesses.
//
// Usage: make_seeds OUTPUT_DIR
// Creates OUTPUT_DIR/adp, OUTPUT_DIR/acmp, OUTPUT_DIR/acmp_adp and
// OUTPUT_DIR/maap, each holding well-formed record sequences (fuzz_record.h)
// for that harness. ADPDUs come from the core's own encoder, adp_build();
// MAAPDUs from the frames a MAAP instance queues; ACMPDUs, whose encoder is
// private to the core, from the IEEE 1722.1-2021 Figure 8-1 layout
// (acmp_frame.c). Each seed then edits the fields a scenario needs, so that
// together they reach every message type and state the harnesses play.
// Exits non-zero, naming the path, if a file cannot be written.

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "acmp_frame.h"
#include "adp.h"
#include "fuzz_ops.h"
#include "fuzz_record.h"
#include "maap.h"
#include "wire.h"

#define SEED_PATH_MAX 512u

struct seed {
	FILE *file;
	char path[SEED_PATH_MAX];
};

static const char *output_dir;

static void fail_path(const char *what, const char *path)
{
	fprintf(stderr, "make_seeds: cannot %s %s: %s\n", what, path, strerror(errno));
	exit(1);
}

static void make_dir(const char *harness)
{
	char path[SEED_PATH_MAX];
	snprintf(path, sizeof path, "%s/%s", output_dir, harness);
	if (mkdir(path, 0777) != 0 && errno != EEXIST) {
		fail_path("create", path);
	}
}

static void seed_open(struct seed *s, const char *harness, const char *name)
{
	snprintf(s->path, sizeof s->path, "%s/%s/%s", output_dir, harness, name);
	s->file = fopen(s->path, "wb");
	if (s->file == NULL) {
		fail_path("open", s->path);
	}
}

static void seed_record(struct seed *s, unsigned op, const uint8_t *payload, size_t len)
{
	uint8_t header[FUZZ_RECORD_HEADER] = { (uint8_t)op, (uint8_t)len };
	if (fwrite(header, 1, sizeof header, s->file) != sizeof header ||
	    fwrite(payload, 1, len, s->file) != len) {
		fail_path("write", s->path);
	}
}

static void seed_op(struct seed *s, unsigned op, uint8_t arg)
{
	seed_record(s, op, &arg, 1u);
}

static void seed_close(struct seed *s)
{
	if (fclose(s->file) != 0) {
		fail_path("close", s->path);
	}
}

// One seed holding a single received frame.
static void seed_frame(const char *harness, const char *name, unsigned op, const uint8_t *frame, size_t len)
{
	struct seed s;
	seed_open(&s, harness, name);
	seed_record(&s, op, frame, len);
	seed_close(&s);
}

// ---- ADP: frames from adp_build() --------------------------------------

static void seed_gptp(void *ctx, unsigned interface, uint64_t *gm_id, uint8_t *domain)
{
	(void)ctx;
	(void)interface;
	*gm_id = FUZZ_GM_ID;
	*domain = FUZZ_GM_DOMAIN;
}

static const struct adp_ports seed_adp_ports = { .gptp = seed_gptp };

// An ADPDU from the core's encoder for entity_id on interface.
static void build_adpdu(uint64_t entity_id, unsigned interface, uint8_t message_type, uint32_t index,
			uint8_t frame[ADP_FRAME_BYTES])
{
	const struct adp_entity entity = { .entity_id = entity_id, .mac = FUZZ_PEER_MAC };
	struct adp a;
	adp_init(&a, &entity, &seed_adp_ports, interface, 0u);
	adp_build(&a, message_type, index, frame);
}

// IEEE 1722.1-2021 6.2.2.7: a discover's entity_id is its target, 0 for all.
static void build_discover(uint64_t target, uint8_t frame[ADP_FRAME_BYTES])
{
	build_adpdu(target, 0u, ADP_MSG_ENTITY_DISCOVER, 0u, frame);
}

static void seed_adp_lifecycle(const uint8_t discover[ADP_FRAME_BYTES])
{
	static const uint8_t steps[][2] = {
		{ ADP_OP_LINK, 0 }, { ADP_OP_LINK, 1 }, { ADP_OP_TIMER, 0 }, { ADP_OP_GM_CHANGE, 0 },
		{ ADP_OP_TIMER, 0 }, { ADP_OP_SEND_REFUSES, 1 }, { ADP_OP_ENABLE, 0 }, { ADP_OP_POLL, 0 },
		{ ADP_OP_ENABLE, 1 }, { ADP_OP_TIMER, 0 }, { ADP_OP_SEND_REFUSES, 0 }, { ADP_OP_POLL, 0 },
	};
	struct seed s;
	seed_open(&s, "adp", "lifecycle");
	for (size_t i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
		seed_op(&s, steps[i][0], steps[i][1]);
		seed_record(&s, ADP_OP_RX, discover, ADP_FRAME_BYTES);
	}
	seed_close(&s);
}

static void seed_adp(void)
{
	uint8_t frame[ADP_FRAME_BYTES];
	make_dir("adp");
	build_discover(0u, frame);
	seed_frame("adp", "discover-all", ADP_OP_RX, frame, sizeof frame);
	seed_adp_lifecycle(frame);
	build_discover(FUZZ_ENTITY_ID, frame);
	seed_frame("adp", "discover-self", ADP_OP_RX, frame, sizeof frame);
	build_discover(FUZZ_TALKER_ID(0), frame);
	seed_frame("adp", "discover-other", ADP_OP_RX, frame, sizeof frame);
	build_adpdu(FUZZ_TALKER_ID(0), 0u, ADP_MSG_ENTITY_AVAILABLE, 1u, frame);
	seed_frame("adp", "available", ADP_OP_RX, frame, sizeof frame);
	seed_frame("adp", "short", ADP_OP_RX, frame, ADP_FRAME_BYTES - 1u);
}

// ---- ACMP: Figure 8-1 layouts -------------------------------------------

#define SEED_STREAM_ID UINT64_C(0x020000fffe001000)
#define SEED_STREAM_MAC UINT64_C(0x91e0f0000100)

// A command or response naming the fake entity as talker and listener.
static struct acmp_fields acmp_to_entity(uint8_t message_type)
{
	return (struct acmp_fields){
		.message_type = message_type,
		.controller = FUZZ_CONTROLLER_ID,
		.talker = FUZZ_ENTITY_ID,
		.listener = FUZZ_ENTITY_ID,
	};
}

// Binding sink 0 to talker 0, as a controller would (Milan v1.2 5.5.3.5.3).
static struct acmp_fields acmp_bind(void)
{
	struct acmp_fields f = acmp_to_entity(ACMP_MSG_BIND_RX_COMMAND);
	f.talker = FUZZ_TALKER_ID(0);
	return f;
}

// The talker's answer to the first probe after acmp_bind() (sequence_id 0).
static struct acmp_fields acmp_probe_answer(void)
{
	struct acmp_fields f = acmp_bind();
	f.message_type = ACMP_MSG_PROBE_TX_RESPONSE;
	f.stream_id = SEED_STREAM_ID;
	f.dest_mac = SEED_STREAM_MAC;
	f.vlan_id = 2u;
	f.connection_count = 1u;
	f.flags = ACMP_FLAG_FAST_CONNECT;
	return f;
}

static void seed_acmp_fields(struct seed *s, unsigned interface, const struct acmp_fields *f)
{
	uint8_t frame[ACMP_FRAME_BYTES];
	acmp_frame_build(f, FUZZ_PEER_MAC, frame);
	seed_record(s, ACMP_OP_RX | (interface << 4), frame, sizeof frame);
}

static void seed_acmp_message_types(void)
{
	for (uint8_t type = 0; type <= ACMP_MSG_GET_TX_CONNECTION_RESPONSE; ++type) {
		char name[32];
		snprintf(name, sizeof name, "message-%02u", (unsigned)type);
		struct seed s;
		seed_open(&s, "acmp", name);
		struct acmp_fields f = acmp_to_entity(type);
		seed_acmp_fields(&s, 0u, &f);
		seed_close(&s);
	}
}

// Bind, settle on the probe answer, register, read back, then unbind.
static void seed_acmp_settle(void)
{
	struct seed s;
	seed_open(&s, "acmp", "bind-settle-unbind");
	struct acmp_fields f = acmp_bind();
	seed_acmp_fields(&s, 0u, &f);
	f = acmp_probe_answer();
	seed_acmp_fields(&s, 0u, &f);
	seed_op(&s, ACMP_OP_TK_REGISTERED, 0u);
	f = acmp_bind();
	f.message_type = ACMP_MSG_GET_RX_STATE_COMMAND;
	seed_acmp_fields(&s, 0u, &f);
	seed_op(&s, ACMP_OP_TK_UNREGISTERED, 0u);
	f.message_type = ACMP_MSG_UNBIND_RX_COMMAND;
	seed_acmp_fields(&s, 0u, &f);
	seed_close(&s);
}

// Refused sends fill the owed set until binds are declined, then drain it.
static void seed_acmp_owed(void)
{
	struct seed s;
	seed_open(&s, "acmp", "owed-bound");
	seed_op(&s, ACMP_OP_SEND_REFUSES, 1u);
	for (uint16_t sink = 0; sink < 6u; ++sink) {
		struct acmp_fields f = acmp_bind();
		f.listener_uid = sink % 4u;
		f.sequence_id = sink;
		seed_acmp_fields(&s, sink % 4u / 2u, &f);
	}
	seed_op(&s, ACMP_OP_SEND_REFUSES, 0u);
	for (unsigned i = 0; i < ACMP_OWED_MAX; ++i) {
		seed_op(&s, ACMP_OP_POLL, 0u);
	}
	seed_close(&s);
}

// Unanswered probes walk the retry and timeout states (Milan v1.2 5.5.3.5.16).
static void seed_acmp_timeouts(void)
{
	struct seed s;
	seed_open(&s, "acmp", "probe-timeouts");
	struct acmp_fields f = acmp_bind();
	seed_acmp_fields(&s, 0u, &f);
	for (unsigned i = 0; i < 8u; ++i) {
		seed_op(&s, ACMP_OP_TIMER, 255u);
	}
	seed_close(&s);
}

static void seed_acmp(void)
{
	make_dir("acmp");
	seed_acmp_message_types();
	seed_acmp_settle();
	seed_acmp_owed();
	seed_acmp_timeouts();
}

// ---- ACMP discovery: ADPDUs from adp_build() ---------------------------

static void seed_discovery_frame(struct seed *s, unsigned sink, uint8_t message_type, uint32_t index)
{
	uint8_t frame[ADP_FRAME_BYTES];
	unsigned interface = sink / 2u;
	build_adpdu(FUZZ_TALKER_ID(sink), interface, message_type, index, frame);
	seed_record(s, ACMP_OP_RX | (interface << 4), frame, sizeof frame);
}

// Advertise, re-advertise, restart the index, depart (Milan v1.2 5.6.4.5).
static void seed_acmp_adp_sequence(unsigned sink)
{
	char name[32];
	snprintf(name, sizeof name, "talker-%u", sink);
	struct seed s;
	seed_open(&s, "acmp_adp", name);
	seed_discovery_frame(&s, sink, ADP_MSG_ENTITY_AVAILABLE, 1u);
	seed_op(&s, ACMP_OP_TIMER | ((sink / 2u) << 4), 255u);
	seed_discovery_frame(&s, sink, ADP_MSG_ENTITY_AVAILABLE, 2u);
	seed_discovery_frame(&s, sink, ADP_MSG_ENTITY_AVAILABLE, 1u);
	seed_discovery_frame(&s, sink, ADP_MSG_ENTITY_DEPARTING, 0u);
	seed_close(&s);
}

// Silence past valid_time expires the discovery (Milan v1.2 5.6.4.5.4).
static void seed_acmp_adp_expiry(void)
{
	struct seed s;
	seed_open(&s, "acmp_adp", "valid-time-expiry");
	seed_discovery_frame(&s, 0u, ADP_MSG_ENTITY_AVAILABLE, 1u);
	for (unsigned i = 0; i < 12u; ++i) {
		seed_op(&s, ACMP_OP_TIMER, 255u);
	}
	seed_close(&s);
}

static void seed_acmp_adp(void)
{
	make_dir("acmp_adp");
	for (unsigned sink = 0; sink < 4u; ++sink) {
		seed_acmp_adp_sequence(sink);
	}
	seed_acmp_adp_expiry();
}

// ---- MAAP: frames a MAAP instance queues --------------------------------

static bool seed_send(void *ctx, unsigned interface, const uint8_t *frame, size_t len)
{
	(void)ctx;
	(void)interface;
	(void)frame;
	(void)len;
	return false;
}

static void seed_timer_start(void *ctx, unsigned interface, uint32_t delay_ms)
{
	(void)ctx;
	(void)interface;
	(void)delay_ms;
}

static void seed_timer_stop(void *ctx, unsigned interface)
{
	(void)ctx;
	(void)interface;
}

static void seed_range(void *ctx, unsigned interface, uint64_t base, uint16_t count, bool valid)
{
	(void)ctx;
	(void)interface;
	(void)base;
	(void)count;
	(void)valid;
}

static uint32_t seed_clock(void *ctx)
{
	(void)ctx;
	return FUZZ_MAAP_CLOCK;
}

static const struct maap_ports seed_maap_ports = {
	.send = seed_send, .timer_start = seed_timer_start, .timer_stop = seed_timer_stop,
	.range = seed_range, .clock = seed_clock,
};

// The PROBE the harness's instance sends first: same MAC, count and clock.
static void build_own_probe(uint8_t frame[MAAP_FRAME_BYTES])
{
	struct maap m;
	if (!maap_init(&m, &seed_maap_ports, 0u, FUZZ_ENTITY_MAC, FUZZ_MAAP_COUNT) || !maap_begin(&m, 0u)) {
		fprintf(stderr, "make_seeds: MAAP refused the harness configuration\n");
		exit(1);
	}
	memcpy(frame, m.queue[0], MAAP_FRAME_BYTES);
}

// The same frame from a peer, as message_type; IEEE 1722-2016 Figure B.1.
static void as_peer(uint8_t frame[MAAP_FRAME_BYTES], uint8_t message_type)
{
	wire_put_be(frame + 6, FUZZ_PEER_MAC, 6);
	frame[15] = message_type;
}

// A peer's DEFEND to this instance names the requested range as conflicting.
static void as_defend(uint8_t frame[MAAP_FRAME_BYTES])
{
	as_peer(frame, MAAP_MSG_DEFEND);
	wire_put_be(frame, FUZZ_ENTITY_MAC, 6);
	memcpy(frame + 34, frame + 26, 8);
}

// Probing to the end, then a peer's PROBE of the held range draws a DEFEND.
static void seed_maap_defending(const uint8_t probe[MAAP_FRAME_BYTES])
{
	struct seed s;
	seed_open(&s, "maap", "defend-held-range");
	for (unsigned i = 0; i <= MAAP_PROBE_RETRANSMITS; ++i) {
		seed_op(&s, MAAP_OP_TIMER, 0u);
		seed_op(&s, MAAP_OP_POLL, 0u);
	}
	seed_record(&s, MAAP_OP_RX, probe, MAAP_FRAME_BYTES);
	seed_op(&s, MAAP_OP_POLL, 0u);
	seed_close(&s);
}

static void seed_maap(void)
{
	uint8_t own[MAAP_FRAME_BYTES];
	uint8_t frame[MAAP_FRAME_BYTES];
	make_dir("maap");
	build_own_probe(own);
	seed_frame("maap", "own-probe", MAAP_OP_RX, own, sizeof own);
	for (uint8_t type = MAAP_MSG_PROBE; type <= MAAP_MSG_ANNOUNCE; ++type) {
		char name[32];
		snprintf(name, sizeof name, "peer-message-%u", (unsigned)type);
		memcpy(frame, own, sizeof frame);
		as_peer(frame, type);
		seed_frame("maap", name, MAAP_OP_RX, frame, sizeof frame);
	}
	memcpy(frame, own, sizeof frame);
	as_defend(frame);
	seed_frame("maap", "defend-to-us", MAAP_OP_RX, frame, sizeof frame);
	memcpy(frame, own, sizeof frame);
	as_peer(frame, MAAP_MSG_PROBE);
	seed_maap_defending(frame);
}

int main(int argc, char **argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: make_seeds OUTPUT_DIR\n");
		return 2;
	}
	output_dir = argv[1];
	if (mkdir(output_dir, 0777) != 0 && errno != EEXIST) {
		fail_path("create", output_dir);
	}
	seed_adp();
	seed_acmp();
	seed_acmp_adp();
	seed_maap();
	return 0;
}
