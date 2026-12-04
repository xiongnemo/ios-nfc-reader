/*
 * reader_japan_ic.c -- Japan's interoperable transit IC cards (transit.h): Suica (JR East), ICOCA (JR West), PASMO,
 * Kitaca, TOICA, manaca, SUGOCA, nimoca, Hayakaken, PiTaPa -- one FeliCa format (system 0003), so one module.
 * Mobile Suica / ICOCA on a phone read the same.
 *
 * History: service 0x090F, 20 blocks, newest first, readable without a key. Per block: console type (0), process
 * type (1), date (4-5: 7 bits year from 2000, 4 month, 5 day), entry line / station (6, 7), exit line / station
 * (8, 9) -- a bus: line (6-7), stop (8-9); a shop: time (6-7) --, balance after (10-11, little-endian), region
 * (15; area = region >> 6). The fare is what the balance fell by since the record before. Which card it is: the
 * services only that card has (Request Service, one round trip).
 *
 * Station names from stations.h's table when one is loaded (Metrodroid's, GPL-3.0-or-later: data/DATA-NOTICE.md);
 * else, and for a code the table lacks, the codes (area, line, station). The gate times (service 0x108F): later.
 */
#include <stdio.h>
#include <string.h>

#include "apdu.h"
#include "felica.h"
#include "stations.h"
#include "transit.h"

#define SYSTEM_JAPAN_IC 0x0003
#define SERVICE_HISTORY 0x090f
#define SERVICE_ATTRIBUTE 0x008b
#define HISTORY_BLOCKS 20

/* two services each that only this card has (from the cards' service lists; any one present names it) */
static const struct {
	const char *name;
	const char *issuer;
	uint16_t service[2];
} cards[] = {
	{ "Suica", "JR East", { 0x1808, 0x180a } },
	{ "ICOCA", "JR West", { 0x1a48, 0x1a4a } },
	{ "PASMO", "PASMO (Tokyo)", { 0x1cc8, 0x1cca } },
	{ "Kitaca", "JR Hokkaido", { 0x2088, 0x208b } },
	{ "TOICA", "JR Central", { 0x1e08, 0x1e0a } },
	{ "manaca", "Nagoya", { 0x9888, 0x988b } },
	{ "SUGOCA", "JR Kyushu", { 0x204b, 0x21c8 } },
	{ "nimoca", "Nishitetsu", { 0x1f48, 0x1f4a } },
	{ "Hayakaken", "Fukuoka City Subway", { 0x2448, 0x244a } },
	{ "PiTaPa", "Surutto KANSAI", { 0x1b88, 0x1b8a } },
};
#define CARDS (sizeof(cards) / sizeof(cards[0]))

static const char *
process_name(uint8_t process)
{
	switch (process) {
	case 0x01: return "ride";
	case 0x02: return "top-up";
	case 0x03: return "ticket purchase";
	case 0x04: return "fare adjustment";
	case 0x05: return "admission payment";
	case 0x06: return "booth exit";
	case 0x07: return "new card";
	case 0x08: return "booth deduction";
	case 0x0d: case 0x0f: return "bus";
	case 0x11: return "reissue";
	case 0x13: return "Shinkansen";
	case 0x14: return "entry (auto top-up)";
	case 0x15: return "exit (auto top-up)";
	case 0x1f: return "bus top-up";
	case 0x23: return "bus special ticket";
	case 0x46: case 0xc6: return "purchase";
	case 0x48: return "bonus top-up";
	case 0x49: return "register top-up";
	case 0x4a: return "purchase cancelled";
	case 0x4b: case 0xcb: return "admission";
	case 0x84: return "third-party payment";
	case 0x85: return "third-party admission";
	default: return "transaction";
	}
}

static int
is_ticket_machine(uint8_t console)
{
	return console == 0x03 || console == 0x07 || console == 0x08 || (console >= 0x12 && console <= 0x15);
}

static void
describe(const uint8_t *b, struct card_record *rec)
{
	uint8_t console = b[0], process = b[1];
	unsigned area = b[15] >> 6;

	snprintf(rec->what, sizeof(rec->what), "%s", process_name(process));
	if (console == 0xc7 || console == 0xc8) {               /* a shop / a vending machine: it keeps the time */
		snprintf(rec->time, sizeof(rec->time), "%02u:%02u", b[6] >> 3, (unsigned)((b[6] & 7) << 3 | b[7] >> 5));
		snprintf(rec->place, sizeof(rec->place), "%s", console == 0xc7 ? "shop" : "vending machine");
	} else if (process == 0x46 || process == 0x4a || process == 0x4b || process == 0xc6 || process == 0xcb) {
		/* a sale at some other console (12-05, a real ICOCA: one shown as a station pair before): no stations in it */
		snprintf(rec->place, sizeof(rec->place), "shop");
	} else if (process == 0x02 && !is_ticket_machine(console)) {
		snprintf(rec->place, sizeof(rec->place), "top-up machine");
	} else if (console == 0x05) {
		const char *stop = stations_bus((unsigned)(b[6] << 8 | b[7]), (unsigned)(b[8] << 8 | b[9]));

		if (stop != NULL) {
			snprintf(rec->place, sizeof(rec->place), "bus: %s", stop);
		} else {
			snprintf(rec->place, sizeof(rec->place), "bus line %04X stop %04X", b[6] << 8 | b[7], b[8] << 8 | b[9]);
		}
	} else if (is_ticket_machine(console)) {
		const char *at = stations_rail(b[15], b[6], b[7]);

		if (at != NULL) {
			snprintf(rec->place, sizeof(rec->place), "%s", at);
		} else {
			snprintf(rec->place, sizeof(rec->place), "area %u line %02X station %02X", area, b[6], b[7]);
		}
	} else {
		/* a ride: the station names where the table has them (stations.h), else the codes, each side on its own */
		const char *from = stations_rail(b[15], b[6], b[7]), *to = stations_rail(b[15], b[8], b[9]);
		char from_code[16], to_code[16];

		if (from == NULL && to == NULL) {
			snprintf(rec->place, sizeof(rec->place), "area %u: %02X-%02X -> %02X-%02X", area, b[6], b[7], b[8], b[9]);
		} else {
			snprintf(from_code, sizeof(from_code), "%02X-%02X", b[6], b[7]);
			snprintf(to_code, sizeof(to_code), "%02X-%02X", b[8], b[9]);
			snprintf(rec->place, sizeof(rec->place), "%s \xe2\x86\x92 %s", from ? from : from_code, to ? to : to_code);
		}
	}
	card_utf8_fit(rec->place);
}

static int
probe(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info)
{
	uint16_t systems[8], codes[2 * CARDS], versions[2 * CARDS];
	uint8_t history[HISTORY_BLOCKS][FELICA_BLOCK], block[FELICA_BLOCK];
	int n_systems, n_history = 0, found = -1;
	char idm[17];

	(void)terminal;
	n_systems = felica_system_codes(target, systems, 8);
	for (int i = 0; i < n_systems && found < 0; i++) {
		found = systems[i] == SYSTEM_JAPAN_IC ? i : -1;
	}
	if (found < 0) {
		return 0;
	}
	/* which card: one Request Service with every card's own services */
	found = -1;
	for (size_t i = 0; i < CARDS; i++) {
		codes[2 * i] = cards[i].service[0], codes[2 * i + 1] = cards[i].service[1];
	}
	if (felica_request_service(target, codes, (int)(2 * CARDS), versions) == 0) {
		for (size_t i = 0; i < 2 * CARDS; i++) {
			if (versions[i] != 0xffff) {
				found = found < 0 || found == (int)(i / 2) ? (int)(i / 2) : -2;    /* (two cards: unsure) */
			}
		}
	}
	info->kind = CARD_TRANSIT;
	snprintf(info->reader, sizeof(info->reader), "japan-ic");
	snprintf(info->issuer, sizeof(info->issuer), "%s", found >= 0 ? cards[found].issuer : "Japan transit IC");
	snprintf(info->title, sizeof(info->title), "%s", found >= 0 ? cards[found].name : "Japan transit IC card");
	hex_string(target->uid, 8, idm, sizeof(idm));
	card_field(info, "FeliCa IDm", idm, 0);
	/* the history, newest first; empty blocks (no date) are skipped */
	for (int b = 0; b < HISTORY_BLOCKS; b++) {
		int r = felica_read(target, SERVICE_HISTORY, (uint8_t)b, block);

		if (r != 0) {
			break;
		}
		if (block[4] == 0 && block[5] == 0) {
			continue;
		}
		memcpy(history[n_history++], block, FELICA_BLOCK);
	}
	if (n_history > 0) {
		info->has_balance = 1;
		info->balance = history[0][10] | history[0][11] << 8;
	} else if (felica_read(target, SERVICE_ATTRIBUTE, 0, block) == 0) {
		info->has_balance = 1;          /* (no history yet: the attribute block's balance, bytes 11-12 -- to check) */
		info->balance = block[11] | block[12] << 8;
	}
	info->balance_currency = 392;
	for (int i = 0; i < n_history && info->record_count < CARD_RECORDS_MAX; i++) {
		const uint8_t *b = history[i];
		struct card_record *rec = &info->record[info->record_count++];
		unsigned date = (unsigned)(b[4] << 8 | b[5]);
		int64_t after = b[10] | b[11] << 8;

		memset(rec, 0, sizeof(*rec));
		snprintf(rec->date, sizeof(rec->date), "%04u-%02u-%02u", 2000 + (date >> 9), (date >> 5) & 0xf, date & 0x1f);
		rec->currency = 392;
		rec->has_balance_after = 1;
		rec->balance_after = after;
		if (i + 1 < n_history) {
			rec->amount = after - (history[i + 1][10] | history[i + 1][11] << 8);
		} else {
			rec->amount_unknown = 1;        /* (the oldest: nothing before it to subtract) */
		}
		describe(b, rec);
	}
	if (!info->has_balance) {
		snprintf(info->error, sizeof(info->error), "the card gave neither history nor balance");
		return -1;
	}
	return 1;
}

const struct card_reader card_reader_japan_ic = { "japan-ic", NFC_TECH_FELICA, probe };
