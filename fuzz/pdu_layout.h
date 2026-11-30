// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Field offsets of the frames the harnesses build and check, one table per
// PDU, shared by the fake ports, the ACMPDU encoder (acmp_frame.c) and the
// seed generator (make_seeds.c), so that each offset is written once.
//
// Frames are untagged Ethernet frames (docs/PORTING.md, frames and buffers):
// a 14-octet header, then the AVTP control PDU. PDU offsets count from the
// PDU's first octet, the subtype.

#ifndef FUZZ_PDU_LAYOUT_H
#define FUZZ_PDU_LAYOUT_H

#include <stdint.h>

#include "wire.h"

// IEEE 802.3 header of an untagged frame.
#define ETH_DESTINATION 0u
#define ETH_SOURCE 6u
#define ETH_ETHERTYPE 12u
#define ETH_HEADER_BYTES 14u

// IEEE 1722-2016 Table 5 EtherType and Table 6 subtypes; MAAP is Annex B.
#define AVTP_ETHERTYPE 0x22F0u
#define MAAP_SUBTYPE 0xFEu

// IEEE 1722.1-2021 Figure 6-1 ADPDU and Figure 8-1 ACMPDU common header:
// subtype; version and message_type; valid_time or status, with
// control_data_length.
#define PDU_SUBTYPE 0u
#define PDU_MESSAGE_TYPE 1u
#define PDU_STATUS_LENGTH 2u
#define PDU_LENGTH_MASK 0x07FFu

// IEEE 1722.1-2021 Figure 6-1 ADPDU.
#define ADPDU_ENTITY_ID 4u

// IEEE 1722.1-2021 Figure 8-1 ACMPDU.
#define ACMPDU_STREAM_ID 4u
#define ACMPDU_CONTROLLER 12u
#define ACMPDU_TALKER 20u
#define ACMPDU_LISTENER 28u
#define ACMPDU_TALKER_UID 36u
#define ACMPDU_LISTENER_UID 38u
#define ACMPDU_DEST_MAC 40u
#define ACMPDU_CONNECTION_COUNT 46u
#define ACMPDU_SEQUENCE_ID 48u
#define ACMPDU_FLAGS 50u
#define ACMPDU_VLAN_ID 52u

// IEEE 1722-2016 Figure B.1 MAAPDU: after subtype and message_type, a 16-bit
// word of maap_version (5 bits, B.2.3) above control_data_length (11 bits,
// B.2.1); then stream_id, the requested range and the conflict range, each a
// 6-octet start and a 2-octet count.
#define MAAPDU_REQUESTED 12u
#define MAAPDU_REQUESTED_COUNT 18u
#define MAAPDU_CONFLICT 20u
#define MAAPDU_CONFLICT_COUNT 26u
#define MAAPDU_RANGE_BYTES 8u
#define MAAP_VERSION 1u
#define MAAP_CONTROL_DATA_LENGTH 16u
#define MAAP_VERSION_LENGTH ((MAAP_VERSION << 11) | MAAP_CONTROL_DATA_LENGTH)

// A 6-octet MAC address field, as the low 48 bits.
static inline uint64_t layout_mac(const uint8_t *p)
{
	return ((uint64_t)wire_be32(p) << 16) | wire_be16(p + 4);
}

#endif
