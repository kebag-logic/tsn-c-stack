// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Operation codes of the harness records (fuzz_record.h), and the identities
// the harnesses give their cores.
//
// The low nibble of a record's operation octet selects the operation, modulo
// the harness's operation count, so every octet value is a valid operation.
// The ACMP harnesses read the receiving or expiring interface from the high
// nibble. The seed generator (make_seeds.c) writes records with these codes.

#ifndef FUZZ_OPS_H
#define FUZZ_OPS_H

#include <stdint.h>

#define FUZZ_OP(op_octet, count) (((unsigned)(op_octet) & 0x0Fu) % (count))
#define FUZZ_INTERFACE(op_octet) ((unsigned)(op_octet) >> 4)

// Locally administered identities, so that no seed names a real device.
#define FUZZ_ENTITY_ID UINT64_C(0x020000fffe000001)
#define FUZZ_ENTITY_MAC UINT64_C(0x020000000001)
#define FUZZ_PEER_MAC UINT64_C(0x020000000002)
#define FUZZ_CONTROLLER_ID UINT64_C(0x020000fffe0000c0)
#define FUZZ_TALKER_ID(k) (UINT64_C(0x020000fffe000010) + (uint64_t)(k))
#define FUZZ_GM_ID UINT64_C(0x020000fffe0000a0)
#define FUZZ_GM_DOMAIN 0u
// The MAAP instance's address count and clock sample, so seeds can predict
// the range it probes first.
#define FUZZ_MAAP_COUNT 8u
#define FUZZ_MAAP_CLOCK 0x5eed0003u

// ADP and MAAP each run on one interface; every port call must name it.
#define FUZZ_ADP_INTERFACE 0u
#define FUZZ_MAAP_INTERFACE 0u

// The fake ACMP entity (acmp_fake.h). Sinks 0 and 1 listen on interface 0
// and sinks 2 and 3 on interface 1; sources alternate between the two, so
// each interface carries listener and talker traffic. Interface i sends from
// its own MAC address.
#define FUZZ_ACMP_INTERFACES 2u
#define FUZZ_ACMP_SINKS 4u
#define FUZZ_ACMP_SOURCES 4u
#define FUZZ_SINK_INTERFACE(sink) ((unsigned)(sink) / 2u)
#define FUZZ_SOURCE_INTERFACE(source) ((unsigned)(source) % 2u)
#define FUZZ_ACMP_MAC(interface) (FUZZ_ENTITY_MAC + (uint64_t)(interface))
// An ACMP TIMER record advances the fake clock by its argument times this.
#define FUZZ_ACMP_CLOCK_STEP_MS 8u

// fuzz_adp.c: the payload of ADP_OP_RX is a frame for adp_rx().
enum adp_fuzz_op {
	ADP_OP_RX = 0,
	ADP_OP_TIMER,
	ADP_OP_POLL,
	ADP_OP_LINK,
	ADP_OP_GM_CHANGE,
	ADP_OP_ENABLE,
	ADP_OP_SEND_REFUSES,
	ADP_OP_COUNT,
};

// fuzz_acmp.c and fuzz_acmp_adp.c: the payload of ACMP_OP_RX is a frame for
// acmp_rx() or acmp_adp_rx(); the others take their argument octet.
enum acmp_fuzz_op {
	ACMP_OP_RX = 0,
	ACMP_OP_TIMER,
	ACMP_OP_POLL,
	ACMP_OP_SEND_REFUSES,
	ACMP_OP_LOCK,
	ACMP_OP_SOURCE_VALID,
	ACMP_OP_TK_REGISTERED,
	ACMP_OP_TK_UNREGISTERED,
	ACMP_OP_TK_KIND,
	ACMP_OP_STARTED,
	ACMP_OP_LISTENER_REGISTERED,
	ACMP_OP_DECLARING,
	ACMP_OP_COUNT,
};

// fuzz_maap.c: the payload of MAAP_OP_RX is a frame for maap_rx().
enum maap_fuzz_op {
	MAAP_OP_RX = 0,
	MAAP_OP_TIMER,
	MAAP_OP_POLL,
	MAAP_OP_OPERATIONAL,
	MAAP_OP_SEND_REFUSES,
	MAAP_OP_RESTART,
	MAAP_OP_COUNT,
};

#endif
