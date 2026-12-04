/* apdu.c -- ISO 7816-4 over ISO-DEP (apdu.h). */
#include <stdio.h>
#include <string.h>

#include "apdu.h"

static int
exchange(const struct nfc_target *target, const uint8_t *command, size_t length, struct apdu_answer *answer)
{
	uint8_t raw[APDU_ANSWER_MAX + 2];
	size_t got = 0;

	if (target->transceive(target->ctx, command, length, raw, sizeof(raw), &got) != 0 || got < 2) {
		return -1;
	}
	answer->sw = (uint16_t)(raw[got - 2] << 8 | raw[got - 1]);
	answer->length = got - 2;
	memcpy(answer->data, raw, answer->length);
	return 0;
}

int
apdu(const struct nfc_target *target, const uint8_t *command, size_t length, struct apdu_answer *answer)
{
	uint8_t again[262];

	if (length < 4 || length > sizeof(again)) {
		return -1;
	}
	if (exchange(target, command, length, answer) != 0) {
		return -1;
	}
	if ((answer->sw >> 8) == 0x6c) {        /* wrong Le: the same command with the Le the card said */
		memcpy(again, command, length);
		again[length - 1] = (uint8_t)answer->sw;
		if (exchange(target, again, length, answer) != 0) {
			return -1;
		}
	}
	/* 61 xx: more data waits; GET RESPONSE until it is all here (appended) */
	for (int rounds = 0; (answer->sw >> 8) == 0x61 && rounds < 8; rounds++) {
		uint8_t get[5] = { 0x00, 0xc0, 0x00, 0x00, (uint8_t)answer->sw };
		struct apdu_answer more;

		if (exchange(target, get, sizeof(get), &more) != 0) {
			return -1;
		}
		if (answer->length + more.length > sizeof(answer->data)) {
			more.length = sizeof(answer->data) - answer->length;
		}
		memcpy(answer->data + answer->length, more.data, more.length);
		answer->length += more.length;
		answer->sw = more.sw;
	}
	return 0;
}

int
apdu_select(const struct nfc_target *target, const uint8_t *name, size_t length, struct apdu_answer *answer)
{
	uint8_t command[5 + 16 + 1];

	if (length > 16) {
		return -1;
	}
	command[0] = 0x00, command[1] = 0xa4, command[2] = 0x04, command[3] = 0x00, command[4] = (uint8_t)length;
	memcpy(command + 5, name, length);
	command[5 + length] = 0x00;
	return apdu(target, command, 6 + length, answer);
}

int
apdu_read_record(const struct nfc_target *target, uint8_t sfi, uint8_t record, struct apdu_answer *answer)
{
	uint8_t command[5] = { 0x00, 0xb2, record, (uint8_t)(sfi << 3 | 4), 0x00 };

	return apdu(target, command, sizeof(command), answer);
}

void
hex_string(const uint8_t *bytes, size_t length, char *out, size_t size)
{
	size_t n = 0;

	if (size == 0) {
		return;
	}
	out[0] = 0;
	for (size_t i = 0; i < length && n + 3 <= size; i++) {
		n += (size_t)snprintf(out + n, size - n, "%02X", bytes[i]);
	}
}
