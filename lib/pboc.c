/* pboc.c -- the PBOC electronic purse (pboc.h). */
#include <stdio.h>
#include <string.h>

#include "pboc.h"

int
pboc_read_binary(const struct nfc_target *target, uint8_t sfi, struct apdu_answer *answer)
{
	uint8_t command[5] = { 0x00, 0xb0, (uint8_t)(0x80 | sfi), 0x00, 0x00 };

	if (apdu(target, command, sizeof(command), answer) != 0 || answer->sw != 0x9000) {
		return -1;
	}
	return 0;
}

int
pboc_balance(const struct nfc_target *target, int64_t *balance)
{
	static const uint8_t get_balance[5] = { 0x80, 0x5c, 0x00, 0x02, 0x04 };        /* P2 2: the EP */
	struct apdu_answer a;

	if (apdu(target, get_balance, sizeof(get_balance), &a) != 0 || a.sw != 0x9000 || a.length != 4) {
		return -1;
	}
	/* a 32-bit two's complement count of fen (negative: the overdraft is in use) -- to check on a real card */
	*balance = (int32_t)((uint32_t)a.data[0] << 24 | (uint32_t)a.data[1] << 16 | (uint32_t)a.data[2] << 8 | a.data[3]);
	return 0;
}

static int
bcd_ok(const uint8_t *bcd, size_t length)
{
	for (size_t i = 0; i < length; i++) {
		if ((bcd[i] >> 4) > 9 || (bcd[i] & 0xf) > 9) {
			return 0;
		}
	}
	return 1;
}

void
pboc_date(const uint8_t *bcd, char *out, size_t size)
{
	if (!bcd_ok(bcd, 4) || (bcd[0] == 0 && bcd[1] == 0)) {
		snprintf(out, size, "%s", "");
		return;
	}
	snprintf(out, size, "%02X%02X-%02X-%02X", bcd[0], bcd[1], bcd[2], bcd[3]);
}

static const char *
type_name(uint8_t type, int *money_in)
{
	*money_in = 0;
	switch (type) {
	case 0x01: *money_in = 1; return "top-up (deposit)";
	case 0x02: *money_in = 1; return "top-up";
	case 0x03: return "unload";
	case 0x04: return "withdrawal";
	case 0x05: return "purchase (deposit)";
	case 0x06: return "purchase";
	case 0x07: return "overdraft change";
	case 0x08: return "credit purchase";
	case 0x09: return "ride";               /* the "composite purchase" transit terminals make */
	default: return "transaction";
	}
}

/*
 * A record (JR/T 0025): ATC (2), overdraft limit (3), amount (4), type (1), terminal (6), date YYYYMMDD (4),
 * time HHMMSS (3) -- 23 bytes. Unused records are all zero (or the card stops answering).
 */
int
pboc_records(const struct nfc_target *target, uint8_t sfi, struct card_info *info)
{
	int added = 0;

	for (int r = 1; r <= 10 && info->record_count < CARD_RECORDS_MAX; r++) {
		struct apdu_answer a;
		struct card_record *rec = &info->record[info->record_count];
		const uint8_t *d = a.data;
		uint32_t amount;
		int money_in;
		char terminal[13];

		if (apdu_read_record(target, sfi, (uint8_t)r, &a) != 0 || a.sw != 0x9000 || a.length < 23) {
			break;
		}
		if (d[0] == 0 && d[1] == 0 && d[5] == 0 && d[6] == 0 && d[7] == 0 && d[8] == 0) {
			continue;               /* (an empty slot) */
		}
		memset(rec, 0, sizeof(*rec));
		amount = (uint32_t)d[5] << 24 | (uint32_t)d[6] << 16 | (uint32_t)d[7] << 8 | d[8];
		snprintf(rec->what, sizeof(rec->what), "%s", type_name(d[9], &money_in));
		rec->amount = money_in ? (int64_t)amount : -(int64_t)amount;
		rec->currency = 156;
		hex_string(d + 10, 6, terminal, sizeof(terminal));
		snprintf(rec->place, sizeof(rec->place), "terminal %s", terminal);
		pboc_date(d + 16, rec->date, sizeof(rec->date));
		if (bcd_ok(d + 20, 3)) {
			snprintf(rec->time, sizeof(rec->time), "%02X:%02X:%02X", d[20], d[21], d[22]);
		}
		info->record_count++;
		added++;
	}
	return added;
}
