/* felica.c -- FeliCa commands without a key (felica.h). */
#include <string.h>

#include "felica.h"

/* the command code, then the IDm (every command but polling addresses the card by it) */
static size_t
start(const struct nfc_target *target, uint8_t code, uint8_t *frame)
{
	frame[0] = code;
	memcpy(frame + 1, target->uid, 8);
	return 9;
}

/* an answer is ours if it carries the response code and our IDm */
static int
answer_ok(const struct nfc_target *target, uint8_t code, const uint8_t *answer, size_t length, size_t at_least)
{
	return length >= at_least && answer[0] == code && memcmp(answer + 1, target->uid, 8) == 0;
}

int
felica_system_codes(const struct nfc_target *target, uint16_t *codes, int capacity)
{
	uint8_t frame[16], answer[64];
	size_t n = start(target, 0x0c, frame), got = 0;
	int count;

	if (target->uid_length != 8 || target->transceive(target->ctx, frame, n, answer, sizeof(answer), &got) != 0 ||
	    !answer_ok(target, 0x0d, answer, got, 10)) {
		return -1;
	}
	count = answer[9];
	if (got < 10 + 2 * (size_t)count) {
		return -1;
	}
	for (int i = 0; i < count && i < capacity; i++) {
		codes[i] = (uint16_t)(answer[10 + 2 * i] << 8 | answer[11 + 2 * i]);
	}
	return count < capacity ? count : capacity;
}

int
felica_request_service(const struct nfc_target *target, const uint16_t *codes, int count, uint16_t *versions)
{
	uint8_t frame[10 + 2 * FELICA_SERVICES_MAX], answer[16 + 2 * FELICA_SERVICES_MAX];
	size_t n, got = 0;

	if (count < 1 || count > FELICA_SERVICES_MAX || target->uid_length != 8) {
		return -1;
	}
	n = start(target, 0x02, frame);
	frame[n++] = (uint8_t)count;
	for (int i = 0; i < count; i++) {
		frame[n++] = (uint8_t)codes[i];
		frame[n++] = (uint8_t)(codes[i] >> 8);
	}
	if (target->transceive(target->ctx, frame, n, answer, sizeof(answer), &got) != 0 ||
	    !answer_ok(target, 0x03, answer, got, 10) || answer[9] != count || got < 10 + 2 * (size_t)count) {
		return -1;
	}
	for (int i = 0; i < count; i++) {
		versions[i] = (uint16_t)(answer[10 + 2 * i] | answer[11 + 2 * i] << 8);
	}
	return 0;
}

int
felica_read(const struct nfc_target *target, uint16_t service, uint8_t block, uint8_t out[FELICA_BLOCK])
{
	uint8_t frame[16], answer[32 + FELICA_BLOCK];
	size_t n, got = 0;

	if (target->uid_length != 8) {
		return -1;
	}
	n = start(target, 0x06, frame);
	frame[n++] = 1;                         /* one service */
	frame[n++] = (uint8_t)service;
	frame[n++] = (uint8_t)(service >> 8);
	frame[n++] = 1;                         /* one block: a 2-byte element, service 0 of the list, block number */
	frame[n++] = 0x80;
	frame[n++] = block;
	if (target->transceive(target->ctx, frame, n, answer, sizeof(answer), &got) != 0 ||
	    !answer_ok(target, 0x07, answer, got, 11)) {
		return -1;
	}
	if (answer[9] != 0) {                   /* status flag 1: no such block, or not readable */
		return 1;
	}
	if (got < 12 + FELICA_BLOCK || answer[11] != 1) {
		return -1;
	}
	memcpy(out, answer + 12, FELICA_BLOCK);
	return 0;
}
