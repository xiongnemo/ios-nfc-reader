/* reader_tunion.c -- T-Union transit cards (transit.h): JT/T 978 public data, the PBOC purse. */
#include <stdio.h>
#include <string.h>

#include "pboc.h"
#include "transit.h"

static const uint8_t tunion_aid[8] = { 0xa0, 0x00, 0x00, 0x06, 0x32, 0x01, 0x01, 0x05 };

static int
probe(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info)
{
	static const uint8_t pse[] = "1PAY.SYS.DDF01";
	struct apdu_answer a;
	char text[48];
	int64_t balance;

	(void)terminal;
	if (apdu_select(target, tunion_aid, sizeof(tunion_aid), &a) != 0 || a.sw != 0x9000) {
		/* some cards want their directory (the contact PSE) selected first */
		if (apdu_select(target, pse, sizeof(pse) - 1, &a) != 0 || a.sw != 0x9000 ||
		    apdu_select(target, tunion_aid, sizeof(tunion_aid), &a) != 0 || a.sw != 0x9000) {
			return 0;
		}
	}
	info->kind = CARD_TRANSIT;
	snprintf(info->reader, sizeof(info->reader), "t-union");
	snprintf(info->issuer, sizeof(info->issuer), "T-Union");
	snprintf(info->title, sizeof(info->title), "T-Union transit card");
	/*
	 * public data (SFI 0x15, JT/T 978): issuer id (8), application type (1), version (1), card number (10, BCD),
	 * valid from (4), valid to (4), issuer data (2) -- checked 12-05 against a real card's printed number and dates
	 */
	if (pboc_read_binary(target, PBOC_SFI_PUBLIC, &a) == 0 && a.length >= 28) {
		/* the number is 19 digits, kept as 20 BCD digits with a 0 first (12-05: a real card against its print) */
		hex_string(a.data + 10, 10, text, sizeof(text));
		card_field(info, "Card number", text + 1, 0);
		pboc_date(a.data + 20, text, sizeof(text));
		if (text[0]) {
			card_field(info, "Valid from", text, 0);
		}
		pboc_date(a.data + 24, text, sizeof(text));
		if (text[0]) {
			card_field(info, "Valid to", text, 0);
		}
		hex_string(a.data, 8, text, sizeof(text));
		card_field(info, "Issuer id", text, 0);
	}
	if (pboc_balance(target, &balance) == 0) {
		info->has_balance = 1;
		info->balance = balance;
		info->balance_currency = 156;
	} else {
		snprintf(info->error, sizeof(info->error), "the card did not give its balance");
	}
	pboc_records(target, PBOC_SFI_RECORDS, info);
	/* (the trip records in PBOC_SFI_TRIPS -- lines and stations, each city its own codes -- later) */
	return info->has_balance || info->field_count > 0 ? 1 : -1;
}

const struct card_reader card_reader_tunion = { "t-union", NFC_TECH_ISO_DEP, probe };
