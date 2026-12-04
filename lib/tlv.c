/* tlv.c -- BER-TLV (tlv.h). */
#include "tlv.h"

static int
read_tag(const uint8_t **p, const uint8_t *end, uint32_t *tag, int *constructed)
{
	const uint8_t *q = *p;
	uint32_t t;

	if (q >= end) {
		return -1;
	}
	t = *q++;
	if (constructed != NULL) {
		*constructed = (t & 0x20) != 0;
	}
	if ((t & 0x1f) == 0x1f) {               /* more tag bytes follow while bit 8 is set */
		int n = 0;

		do {
			if (q >= end || ++n > 2) {
				return -1;
			}
			t = t << 8 | *q;
		} while (*q++ & 0x80);
	}
	*tag = t;
	*p = q;
	return 1;
}

static int
read_length(const uint8_t **p, const uint8_t *end, size_t *length)
{
	const uint8_t *q = *p;
	size_t n;

	if (q >= end) {
		return -1;
	}
	n = *q++;
	if (n & 0x80) {
		unsigned bytes = n & 0x7f;

		if (bytes == 0 || bytes > 3 || (size_t)(end - q) < bytes) {
			return -1;
		}
		n = 0;
		while (bytes--) {
			n = n << 8 | *q++;
		}
	}
	*length = n;
	*p = q;
	return 1;
}

int
tlv_next(const uint8_t **p, const uint8_t *end, struct tlv *out)
{
	/* (0x00 and 0xff between objects are padding, EMV Book 3 B1) */
	while (*p < end && (**p == 0x00 || **p == 0xff)) {
		(*p)++;
	}
	if (*p >= end) {
		return 0;
	}
	if (read_tag(p, end, &out->tag, &out->constructed) < 0 || read_length(p, end, &out->length) < 0 ||
	    (size_t)(end - *p) < out->length) {
		return -1;
	}
	out->value = *p;
	*p += out->length;
	return 1;
}

int
tlv_find(const uint8_t *data, size_t length, uint32_t tag, struct tlv *out)
{
	const uint8_t *p = data, *end = data + length;
	struct tlv t;
	int r;

	while ((r = tlv_next(&p, end, &t)) == 1) {
		if (t.tag == tag) {
			*out = t;
			return 1;
		}
		if (t.constructed && tlv_find(t.value, t.length, tag, out)) {
			return 1;
		}
	}
	return 0;
}

int
dol_next(const uint8_t **p, const uint8_t *end, uint32_t *tag, size_t *length)
{
	if (*p >= end) {
		return 0;
	}
	if (read_tag(p, end, tag, NULL) < 0 || read_length(p, end, length) < 0) {
		return -1;
	}
	return 1;
}
