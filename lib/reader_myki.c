/*
 * reader_myki.c -- Myki cards (Public Transport Victoria; transit.h): MIFARE DESFire with applications 0x11F2 and 0xF010F2. Only the card
 * number can be read (application 0x11F2, file 15: 308425 and eight more digits, little-endian, then a Luhn digit);
 * the balance and the trips are behind keys, and stay there.
 */
#include <stdio.h>
#include <string.h>

#include "desfire.h"
#include "transit.h"

#define MYKI_APP 0x11f2
#define MYKI_APP2 0xf010f2
#define MYKI_PREFIX 308425u

static uint32_t
le32(const uint8_t *b)
{
	return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static char
luhn(const char *digits)
{
	size_t n = strlen(digits);
	int sum = 0;

	for (size_t i = 0; i < n; i++) {
		int d = digits[n - 1 - i] - '0';

		if (i % 2 == 0) {               /* (from the right, every other digit, starting with the last, doubled) */
			d *= 2;
			d -= d > 9 ? 9 : 0;
		}
		sum += d;
	}
	return (char)('0' + (10 - sum % 10) % 10);
}

static int
probe(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info)
{
	struct apdu_answer a;
	char number[24];

	(void)terminal;
	if (desfire_select(target, MYKI_APP2) != 0 || desfire_select(target, MYKI_APP) != 0) {
		return 0;
	}
	if (desfire_read(target, 15, 0, 0, &a) != 0 || a.length < 8 || le32(a.data) != MYKI_PREFIX ||
	    le32(a.data + 4) > 99999999) {
		return 0;                       /* (the applications, but not Myki's number: some other card) */
	}
	info->kind = CARD_TRANSIT;
	snprintf(info->reader, sizeof(info->reader), "myki");
	snprintf(info->issuer, sizeof(info->issuer), "Public Transport Victoria");
	snprintf(info->title, sizeof(info->title), "Myki");
	snprintf(number, sizeof(number), "%06u%08u", MYKI_PREFIX, le32(a.data + 4));
	number[14] = luhn(number), number[15] = 0;
	card_field(info, "Card number", number, 0);
	card_field(info, "Balance", "locked on the card", 0);
	return 1;
}

const struct card_reader card_reader_myki = { "myki", NFC_TECH_ISO_DEP, probe };
