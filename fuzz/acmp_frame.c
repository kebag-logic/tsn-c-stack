// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Spec-layout ACMPDU encoder; the contract is in acmp_frame.h.

#include "acmp_frame.h"

#include <string.h>

#include "pdu_layout.h"
#include "wire.h"

void acmp_frame_build(const struct acmp_fields *f, uint64_t source_mac, uint8_t frame[ACMP_FRAME_BYTES])
{
	uint8_t *pdu = frame + ETH_HEADER_BYTES;
	memset(frame, 0, ACMP_FRAME_BYTES);
	wire_put_be(frame + ETH_DESTINATION, ACMP_MULTICAST_MAC, 6);
	wire_put_be(frame + ETH_SOURCE, source_mac, 6);
	wire_put_be(frame + ETH_ETHERTYPE, ACMP_ETHERTYPE, 2);
	// IEEE 1722.1-2021 Figure 8-1: version 0 beside message_type, and status
	// (5 bits) above control_data_length (11 bits).
	pdu[PDU_SUBTYPE] = ACMP_SUBTYPE;
	pdu[PDU_MESSAGE_TYPE] = f->message_type & 0x0Fu;
	wire_put_be(pdu + PDU_STATUS_LENGTH, ((uint32_t)f->status << 11) | ACMP_CONTROL_DATA_LENGTH, 2);
	wire_put_be(pdu + ACMPDU_STREAM_ID, f->stream_id, 8);
	wire_put_be(pdu + ACMPDU_CONTROLLER, f->controller, 8);
	wire_put_be(pdu + ACMPDU_TALKER, f->talker, 8);
	wire_put_be(pdu + ACMPDU_LISTENER, f->listener, 8);
	wire_put_be(pdu + ACMPDU_TALKER_UID, f->talker_uid, 2);
	wire_put_be(pdu + ACMPDU_LISTENER_UID, f->listener_uid, 2);
	wire_put_be(pdu + ACMPDU_DEST_MAC, f->dest_mac, 6);
	wire_put_be(pdu + ACMPDU_CONNECTION_COUNT, f->connection_count, 2);
	wire_put_be(pdu + ACMPDU_SEQUENCE_ID, f->sequence_id, 2);
	wire_put_be(pdu + ACMPDU_FLAGS, f->flags, 2);
	wire_put_be(pdu + ACMPDU_VLAN_ID, f->vlan_id, 2);
}
