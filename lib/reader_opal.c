/*
 * reader_opal.c -- Opal cards (Transport for NSW; transit.h): MIFARE DESFire, application 0x314553, file 7 -- 16 bytes anyone
 * may read. Read as one 128-bit number with byte 15 first (most significant), the fields from the top bit down:
 * checksum (16), weekly trips (4), auto top-up (1), last action (4), last mode (3), minute of the day (11), day since
 * 1980-01-01 in the card's own time zone (15), balance in cents (21, signed), transaction number (16), (1 unused), last digit of the
 * card number (4), serial (32). The card number: 3085 2200 0000 0000 + serial * 10 + last digit.
 *
 * Opal keeps only the last tap, not a history.
 */
#include <stdio.h>
#include <string.h>

#include "desfire.h"
#include "transit.h"

#define OPAL_APP 0x314553
#define OPAL_FILE 7

/* bits [at, at + count) of the 128-bit big-endian value v (bit 0: the top bit) */
static uint32_t
bits(const uint8_t v[16], unsigned at, unsigned count)
{
	uint32_t x = 0;

	for (unsigned i = at; i < at + count; i++) {
		x = x << 1 | ((v[i / 8] >> (7 - i % 8)) & 1);
	}
	return x;
}

static const char *
action_name(unsigned action)
{
	static const char *names[] = {
		"none", "tap on", "transfer (same mode)", "transfer (other mode)", "tap on (Manly ferry)",
		"transfer (Manly, same)", "transfer (Manly, other)", "tap off (distance fare)", "tap off (flat fare)",
		"journey done (auto on)", "journey done (auto off)", "tap on reversed", "tap on rejected",
	};

	return action < sizeof(names) / sizeof(names[0]) ? names[action] : "transaction";
}

static int
probe(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info)
{
	struct apdu_answer a;
	uint8_t v[16];
	char text[48];
	int status;

	(void)terminal;
	if (desfire_select(target, OPAL_APP) != 0) {
		return 0;
	}
	info->kind = CARD_TRANSIT;
	snprintf(info->reader, sizeof(info->reader), "opal");
	snprintf(info->issuer, sizeof(info->issuer), "Transport for NSW");
	snprintf(info->title, sizeof(info->title), "Opal");
	status = desfire_read(target, OPAL_FILE, 0, 16, &a);
	if (status != 0 || a.length < 16) {
		snprintf(info->error, sizeof(info->error), "file 7 not read (%04X)", status > 0 ? status : 0);
		return -1;
	}
	for (int i = 0; i < 16; i++) {
		v[i] = a.data[15 - i];
	}
	uint32_t serial = bits(v, 96, 32), last_digit = bits(v, 92, 4);
	uint64_t number = 3085220000000000ull + (uint64_t)serial * 10 + last_digit;
	int32_t balance = (int32_t)bits(v, 54, 21);

	if (balance & 0x100000) {
		balance -= 0x200000;            /* (21-bit two's complement) */
	}
	snprintf(text, sizeof(text), "%04u %04u %04u %04u", (unsigned)(number / 1000000000000ull),
	    (unsigned)(number / 100000000 % 10000), (unsigned)(number / 10000 % 10000), (unsigned)(number % 10000));
	card_field(info, "Card number", text, 0);
	snprintf(text, sizeof(text), "%u", bits(v, 16, 4));
	card_field(info, "Weekly trips", text, 0);
	card_field(info, "Auto top-up", bits(v, 20, 1) ? "on" : "off", 0);
	snprintf(text, sizeof(text), "%u", bits(v, 75, 16));
	card_field(info, "Tap counter", text, 0);
	info->has_balance = 1;
	info->balance = balance;
	info->balance_currency = 36;
	/* the last tap */
	unsigned minute = bits(v, 28, 11), day = bits(v, 39, 15), mode = bits(v, 25, 3);
	struct card_record *rec = &info->record[info->record_count++];
	static const char *modes[] = { "rail", "ferry / light rail", "bus" };

	memset(rec, 0, sizeof(*rec));
	card_date(3652 + (int64_t)day, rec->date, sizeof(rec->date));        /* (1970 -> 1980: 3652 days) */
	snprintf(rec->time, sizeof(rec->time), "%02u:%02u", minute / 60 % 24, minute % 60);
	snprintf(rec->what, sizeof(rec->what), "%s", action_name(bits(v, 21, 4)));
	snprintf(rec->place, sizeof(rec->place), "%s", mode < 3 ? modes[mode] : "?");
	rec->amount_unknown = 1;
	rec->currency = 36;
	return 1;
}

const struct card_reader card_reader_opal = { "opal", NFC_TECH_ISO_DEP, probe };
