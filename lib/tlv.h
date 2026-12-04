/*
 * tlv.h -- BER-TLV as EMV uses it (EMV Book 3, Annex B): tags of 1-3 bytes, lengths of 1-3 bytes, constructed
 * objects (bit 6 of the first tag byte) holding more TLVs. Plain C, no allocation: everything points into the input.
 * Part of NFC Reader (2026-12-04): a read-only bank / transit card reader for the iOS port on the Redmi K40.
 */
#ifndef NFCREADER_TLV_H
#define NFCREADER_TLV_H

#include <stddef.h>
#include <stdint.h>

struct tlv {
	uint32_t tag;                   /* the tag's bytes as a number: 0x5a, 0x9f4d, 0xbf0c */
	const uint8_t *value;
	size_t length;
	int constructed;
};

/* The next TLV at *p (before end): 1, or 0 at the end / on padding, -1 on a malformed one. *p moves past it. */
int tlv_next(const uint8_t **p, const uint8_t *end, struct tlv *out);

/* The first TLV with `tag` anywhere in data (depth first, into constructed objects): 1 found, 0 not. */
int tlv_find(const uint8_t *data, size_t length, uint32_t tag, struct tlv *out);

/* DOL (a data object list: tags and lengths, no values), e.g. PDOL 9f38 or the log format 9f4f: the next entry. */
int dol_next(const uint8_t **p, const uint8_t *end, uint32_t *tag, size_t *length);

#endif
