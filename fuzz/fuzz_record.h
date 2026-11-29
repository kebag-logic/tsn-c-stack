// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
//
// Fuzz input records, shared by every receive-path harness in this directory.
//
// A harness input is a sequence of records. Each record is one operation
// octet, one length octet and that many payload octets. A record cut short by
// the end of the input carries the octets that remain. Each harness maps the
// operation octet onto its core's inputs (a received frame, a timer expiry, a
// poll, a port change) and reads an argument from the first payload octet.
//
// A received frame is copied into a heap buffer of exactly its length, so
// AddressSanitizer reports any read past the frame the core was handed: the
// cores must check the length before reading a field (docs/PORTING.md,
// frames and buffers).
//
// Inputs: the libFuzzer input. Outputs: records, frame copies, and an abort
// with a named invariant when a harness check fails.
// Build, run and reproduce: docs/FUZZING.md.

#ifndef FUZZ_RECORD_H
#define FUZZ_RECORD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FUZZ_RECORD_HEADER 2u

struct fuzz_input {
	const uint8_t *data;
	size_t size;
};

struct fuzz_record {
	uint8_t op;
	const uint8_t *payload;
	size_t len;
};

// Take the next record; false once the input is used up.
static inline bool fuzz_next(struct fuzz_input *in, struct fuzz_record *r)
{
	if (in->size < FUZZ_RECORD_HEADER) {
		return false;
	}
	size_t want = in->data[1];
	size_t have = in->size - FUZZ_RECORD_HEADER;
	r->op = in->data[0];
	r->payload = in->data + FUZZ_RECORD_HEADER;
	r->len = want < have ? want : have;
	in->data += FUZZ_RECORD_HEADER + r->len;
	in->size -= FUZZ_RECORD_HEADER + r->len;
	return true;
}

// The first payload octet, or zero for an empty record.
static inline uint8_t fuzz_arg(const struct fuzz_record *r)
{
	return r->len != 0u ? r->payload[0] : 0u;
}

// Report a broken harness invariant the way libFuzzer reports a crash.
static inline void fuzz_fail(const char *what)
{
	fprintf(stderr, "fuzz invariant broken: %s\n", what);
	abort();
}

#define FUZZ_REQUIRE(condition, what) \
	do { \
		if (!(condition)) { \
			fuzz_fail(what); \
		} \
	} while (0)

// Copy a record's payload into a buffer of exactly its length; free() it.
static inline uint8_t *fuzz_frame_copy(const struct fuzz_record *r)
{
	uint8_t *frame = malloc(r->len);
	FUZZ_REQUIRE(frame != NULL || r->len == 0u, "frame copy allocated");
	if (r->len != 0u) {
		memcpy(frame, r->payload, r->len);
	}
	return frame;
}

#endif
