// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Spec-layout ACMPDU encoder; the contract is in acmp_frame.h.

#include "acmp_frame.h"

#include <string.h>

#include "wire.h"

void acmp_frame_build(const struct acmp_fields *f, uint64_t source_mac, uint8_t frame[ACMP_FRAME_BYTES])
{
	uint8_t *pdu = frame + ACMP_HEADER_BYTES;
	memset(frame, 0, ACMP_FRAME_BYTES);
	wire_put_be(frame, ACMP_MULTICAST_MAC, 6);
	wire_put_be(frame + 6, source_mac, 6);
	wire_put_be(frame + 12, ACMP_ETHERTYPE, 2);
	// IEEE 1722.1-2021 Figure 8-1: subtype, version 0 and message_type, then
	// status (5 bits) and control_data_length (11 bits).
	pdu[0] = ACMP_SUBTYPE;
	pdu[1] = f->message_type & 0x0Fu;
	wire_put_be(pdu + 2, ((uint32_t)f->status << 11) | ACMP_CONTROL_DATA_LENGTH, 2);
	wire_put_be(pdu + 4, f->stream_id, 8);
	wire_put_be(pdu + 12, f->controller, 8);
	wire_put_be(pdu + 20, f->talker, 8);
	wire_put_be(pdu + 28, f->listener, 8);
	wire_put_be(pdu + 36, f->talker_uid, 2);
	wire_put_be(pdu + 38, f->listener_uid, 2);
	wire_put_be(pdu + 40, f->dest_mac, 6);
	wire_put_be(pdu + 46, f->connection_count, 2);
	wire_put_be(pdu + 48, f->sequence_id, 2);
	wire_put_be(pdu + 50, f->flags, 2);
	wire_put_be(pdu + 52, f->vlan_id, 2);
}
