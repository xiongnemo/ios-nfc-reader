/* desfire.c -- DESFire native commands, ISO-wrapped (desfire.h). */
#include <string.h>

#include "desfire.h"

static int
wrapped(const struct nfc_target *target, uint8_t command, const uint8_t *data, size_t length, struct apdu_answer *a)
{
	uint8_t apdu_bytes[5 + 255 + 1];

	if (length > 255) {
		return -1;
	}
	apdu_bytes[0] = 0x90, apdu_bytes[1] = command, apdu_bytes[2] = 0, apdu_bytes[3] = 0;
	if (length == 0) {
		apdu_bytes[4] = 0x00;           /* (no Lc: just Le) */
		return apdu(target, apdu_bytes, 5, a);
	}
	apdu_bytes[4] = (uint8_t)length;
	memcpy(apdu_bytes + 5, data, length);
	apdu_bytes[5 + length] = 0x00;
	return apdu(target, apdu_bytes, 6 + length, a);
}

int
desfire_command(const struct nfc_target *target, uint8_t command, const uint8_t *data, size_t length,
    struct apdu_answer *answer)
{
	if (wrapped(target, command, data, length, answer) != 0) {
		return -1;
	}
	for (int frames = 0; answer->sw == DESFIRE_MORE && frames < 16; frames++) {
		struct apdu_answer more;

		if (wrapped(target, 0xaf, NULL, 0, &more) != 0) {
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
desfire_select(const struct nfc_target *target, uint32_t aid)
{
	/* (the AID as GetApplicationIDs lists it and Metrodroid writes it: 0x314553 = 31 45 53 on the air -- 12-05, a real Opal) */
	uint8_t id[3] = { (uint8_t)(aid >> 16), (uint8_t)(aid >> 8), (uint8_t)aid };
	struct apdu_answer a;

	if (desfire_command(target, 0x5a, id, sizeof(id), &a) != 0 || a.sw != DESFIRE_OK) {
		return -1;
	}
	return 0;
}

int
desfire_read(const struct nfc_target *target, uint8_t file, uint32_t offset, uint32_t length,
    struct apdu_answer *answer)
{
	uint8_t args[7] = {
		file, (uint8_t)offset, (uint8_t)(offset >> 8), (uint8_t)(offset >> 16),
		(uint8_t)length, (uint8_t)(length >> 8), (uint8_t)(length >> 16),
	};

	if (desfire_command(target, 0xbd, args, sizeof(args), answer) != 0) {
		return -1;
	}
	return answer->sw == DESFIRE_OK ? 0 : answer->sw;
}
