// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Spec-layout ACMPDU encoder for the fuzz harnesses and the seed generator.
//
// The core's own encoder is private to acmp.c, so the harnesses build the
// commands they send the core from IEEE 1722.1-2021 Figure 8-1 here. The
// frame is untagged, addressed to the ACMP multicast address (Table B.1).

#ifndef FUZZ_ACMP_FRAME_H
#define FUZZ_ACMP_FRAME_H

#include <stdint.h>

#include "acmp.h"

struct acmp_fields {
	uint8_t message_type;
	uint8_t status;
	uint64_t stream_id;
	uint64_t controller;
	uint64_t talker;
	uint64_t listener;
	uint16_t talker_uid;
	uint16_t listener_uid;
	uint64_t dest_mac;
	uint16_t connection_count;
	uint16_t sequence_id;
	uint16_t flags;
	uint16_t vlan_id;
};

void acmp_frame_build(const struct acmp_fields *f, uint64_t source_mac, uint8_t frame[ACMP_FRAME_BYTES]);

#endif
