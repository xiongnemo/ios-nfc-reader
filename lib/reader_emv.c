/* reader_emv.c -- bank cards (emv.h). EMV Book 1 (selection), Book 3 (GPO, READ RECORD, data elements). */
#include <stdio.h>
#include <string.h>

#include "apdu.h"
#include "emv.h"
#include "tlv.h"

static const struct {
	const char *prefix;             /* hex of the AID's RID (and more) */
	const char *scheme;
} schemes[] = {
	{ "A000000003", "Visa" }, { "A000000004", "Mastercard" }, { "A000000333", "UnionPay" },
	{ "A000000025", "American Express" }, { "A000000065", "JCB" }, { "A000000152", "Discover" },
	{ "A000000324", "Discover" }, { "A000000277", "Interac" }, { "A000000524", "RuPay" }, { "A000000658", "Mir" },
	{ "A000000384", "eftpos" }, { "A000000790", "American Express" },     /* (Amex's own in China: "AMEX CHINA") */
};

/* tried one by one when the card has no PPSE (or an empty one) */
static const struct {
	uint8_t aid[8];
	uint8_t length;
} known_aids[] = {
	{ { 0xa0, 0x00, 0x00, 0x00, 0x03, 0x10, 0x10 }, 7 },                    /* Visa */
	{ { 0xa0, 0x00, 0x00, 0x00, 0x03, 0x20, 0x10 }, 7 },                    /* Visa Electron */
	{ { 0xa0, 0x00, 0x00, 0x00, 0x04, 0x10, 0x10 }, 7 },                    /* Mastercard */
	{ { 0xa0, 0x00, 0x00, 0x00, 0x04, 0x30, 0x60 }, 7 },                    /* Maestro */
	{ { 0xa0, 0x00, 0x00, 0x03, 0x33, 0x01, 0x01, 0x01 }, 8 },              /* UnionPay debit */
	{ { 0xa0, 0x00, 0x00, 0x03, 0x33, 0x01, 0x01, 0x02 }, 8 },              /* UnionPay credit */
	{ { 0xa0, 0x00, 0x00, 0x03, 0x33, 0x01, 0x01, 0x03 }, 8 },              /* UnionPay quasi-credit */
	{ { 0xa0, 0x00, 0x00, 0x00, 0x25, 0x01 }, 6 },                          /* American Express */
	{ { 0xa0, 0x00, 0x00, 0x00, 0x65, 0x10, 0x10 }, 7 },                    /* JCB */
	{ { 0xa0, 0x00, 0x00, 0x01, 0x52, 0x30, 0x10 }, 7 },                    /* Discover */
};

/* the digits of BCD bytes, up to an F nibble */
static void
bcd_digits(const uint8_t *bytes, size_t length, char *out, size_t size)
{
	size_t n = 0;

	for (size_t i = 0; i < length * 2 && n + 1 < size; i++) {
		unsigned nibble = i % 2 ? bytes[i / 2] & 0xf : bytes[i / 2] >> 4;

		if (nibble > 9) {
			break;
		}
		out[n++] = (char)('0' + nibble);
	}
	out[n] = 0;
}

static int64_t
bcd_number(const uint8_t *bytes, size_t length)
{
	int64_t v = 0;

	for (size_t i = 0; i < length; i++) {
		v = v * 100 + (bytes[i] >> 4) * 10 + (bytes[i] & 0xf);
	}
	return v;
}

static void
text_of(const uint8_t *bytes, size_t length, char *out, size_t size)
{
	size_t n = 0;

	for (size_t i = 0; i < length && n + 1 < size; i++) {
		out[n++] = bytes[i] >= 0x20 && bytes[i] < 0x7f ? (char)bytes[i] : ' ';
	}
	while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '/')) {
		n--;
	}
	out[n] = 0;
}

static const char *
scheme_of(const char *aid)
{
	for (size_t i = 0; i < sizeof(schemes) / sizeof(schemes[0]); i++) {
		if (strncmp(aid, schemes[i].prefix, strlen(schemes[i].prefix)) == 0) {
			return schemes[i].scheme;
		}
	}
	return "Bank card";
}

/* what a reader puts into the card's PDOL: a zero-amount enquiry, nothing that pays */
static size_t
pdol_data(const uint8_t *pdol, size_t pdol_length, const struct nfc_terminal *terminal, uint8_t *out, size_t size)
{
	const uint8_t *p = pdol, *end = pdol + pdol_length;
	uint16_t country = terminal->country ? terminal->country : 0x0840;
	uint16_t currency = terminal->currency ? terminal->currency : 0x0840;
	uint32_t tag;
	size_t length, n = 0;

	while (dol_next(&p, end, &tag, &length) == 1 && n + length <= size) {
		uint8_t value[32] = { 0 };

		switch (tag) {
		case 0x9f66:                                           /* TTQ: qVSDC / EMV mode, online PIN, signature */
			value[0] = 0x36, value[2] = 0x40;
			break;
		case 0x9f1a: value[0] = (uint8_t)(country >> 8), value[1] = (uint8_t)country; break;
		case 0x5f2a: value[0] = (uint8_t)(currency >> 8), value[1] = (uint8_t)currency; break;
		case 0x9a: memcpy(value, terminal->date, 3); break;
		case 0x9f37: memcpy(value, terminal->unpredictable, 4); break;
		case 0x9f35: value[0] = 0x22; break;                   /* terminal type: attended, online */
		default: break;                                        /* amounts 0, TVR 0, transaction type 0 ... */
		}
		/* (a DOL entry longer than we know is zero-filled past what we set) */
		memcpy(out + n, value, length < sizeof(value) ? length : sizeof(value));
		if (length > sizeof(value)) {
			memset(out + n + sizeof(value), 0, length - sizeof(value));
		}
		n += length;
	}
	return n;
}

static void
take_track2(struct card_info *info, const struct tlv *t, char *pan, size_t pan_size, char *expiry, size_t expiry_size)
{
	char digits[48];
	size_t n = 0;

	for (size_t i = 0; i < t->length * 2 && n + 1 < sizeof(digits); i++) {
		unsigned nibble = i % 2 ? t->value[i / 2] & 0xf : t->value[i / 2] >> 4;

		digits[n++] = nibble == 0xd ? 'D' : nibble <= 9 ? (char)('0' + nibble) : 0;
	}
	digits[n] = 0;
	char *d = strchr(digits, 'D');

	(void)info;
	if (d == NULL) {
		return;
	}
	if (pan[0] == 0 && (size_t)(d - digits) < pan_size) {
		memcpy(pan, digits, (size_t)(d - digits));
		pan[d - digits] = 0;
	}
	if (expiry[0] == 0 && strlen(d + 1) >= 4 && expiry_size >= 6) {
		snprintf(expiry, expiry_size, "%c%c/%c%c", d[3], d[4], d[1], d[2]);     /* YYMM -> MM/YY */
	}
}

/* the data elements a record or the GPO answer carries */
static void
take_elements(struct card_info *info, const uint8_t *data, size_t length, char *pan, size_t pan_size, char *expiry,
    size_t expiry_size, char *name, size_t name_size)
{
	struct tlv t;

	if (pan[0] == 0 && tlv_find(data, length, 0x5a, &t)) {
		bcd_digits(t.value, t.length, pan, pan_size);
	}
	if (expiry[0] == 0 && tlv_find(data, length, 0x5f24, &t) && t.length >= 2) {
		snprintf(expiry, expiry_size, "%02X/%02X", t.value[1], t.value[0]);     /* YYMMDD -> MM/YY */
	}
	if (name[0] == 0 && tlv_find(data, length, 0x5f20, &t)) {
		text_of(t.value, t.length, name, name_size);
	}
	if (tlv_find(data, length, 0x57, &t)) {
		take_track2(info, &t, pan, pan_size, expiry, expiry_size);
	}
}

static const char *
type_name(uint8_t type)
{
	switch (type) {
	case 0x00: return "purchase";
	case 0x01: return "cash";
	case 0x09: return "purchase with cashback";
	case 0x20: return "refund";
	case 0x30: return "balance enquiry";
	default: return "transaction";
	}
}

/* the card's log: where (9F4D: SFI, how many), how each record is laid out (9F4F, a DOL), then the records */
static void
read_log(const struct nfc_target *target, const uint8_t *fci, size_t fci_length, struct card_info *info)
{
	struct apdu_answer a;
	struct tlv t;
	uint8_t sfi = 0, count = 0, format[64];
	size_t format_length = 0;
	static const uint8_t get_9f4d[5] = { 0x80, 0xca, 0x9f, 0x4d, 0x00 }, get_9f4f[5] = { 0x80, 0xca, 0x9f, 0x4f, 0x00 };

	if (tlv_find(fci, fci_length, 0x9f4d, &t) && t.length == 2) {
		sfi = t.value[0], count = t.value[1];
	} else if (apdu(target, get_9f4d, 5, &a) == 0 && a.sw == 0x9000 && tlv_find(a.data, a.length, 0x9f4d, &t) &&
	    t.length == 2) {
		sfi = t.value[0], count = t.value[1];
	}
	if (sfi == 0 || count == 0) {
		return;
	}
	if (apdu(target, get_9f4f, 5, &a) != 0 || a.sw != 0x9000 || !tlv_find(a.data, a.length, 0x9f4f, &t) ||
	    t.length > sizeof(format)) {
		return;
	}
	memcpy(format, t.value, t.length);
	format_length = t.length;
	for (int r = 1; r <= count && info->record_count < CARD_RECORDS_MAX; r++) {
		const uint8_t *p = format, *end = format + format_length;
		size_t at = 0, length;
		uint32_t tag;
		struct card_record *rec = &info->record[info->record_count];
		uint8_t type = 0;

		if (apdu_read_record(target, sfi, (uint8_t)r, &a) != 0 || a.sw != 0x9000 || a.length == 0) {
			break;
		}
		memset(rec, 0, sizeof(*rec));
		while (dol_next(&p, end, &tag, &length) == 1 && at + length <= a.length) {
			const uint8_t *v = a.data + at;

			switch (tag) {
			case 0x9a:
				if (length == 3) {
					snprintf(rec->date, sizeof(rec->date), "20%02X-%02X-%02X", v[0], v[1], v[2]);
				}
				break;
			case 0x9f21:
				if (length == 3) {
					snprintf(rec->time, sizeof(rec->time), "%02X:%02X:%02X", v[0], v[1], v[2]);
				}
				break;
			case 0x9f02: rec->amount = bcd_number(v, length); break;
			case 0x5f2a: rec->currency = (uint16_t)bcd_number(v, length); break;
			case 0x9c: type = v[0]; break;
			case 0x9f4e: text_of(v, length, rec->place, sizeof(rec->place)); break;
			default: break;
			}
			at += length;
		}
		snprintf(rec->what, sizeof(rec->what), "%s", type_name(type));
		if (type != 0x20) {
			rec->amount = -rec->amount;     /* (money out of the account) */
		}
		info->record_count++;
	}
}


/* what one payment application gave */
struct emv_app {
	char aid[33], label[33], pan[20], expiry[6], name[27];
	uint16_t gpo_sw;                /* 0x9000, or what the card answered GPO with */
};

/* one application read: SELECT (its FCI), GPO with a zero-amount PDOL, the records its AFL names; its log too
 * if none was read yet. 0 if the card has no such application. */
static int
read_app(const struct nfc_target *target, const struct nfc_terminal *terminal, const uint8_t *aid, size_t aid_length,
    struct emv_app *app, struct card_info *info)
{
	struct apdu_answer fci, a;
	uint8_t gpo[5 + 2 + 255 + 1];
	struct tlv t;
	size_t n = 0;

	memset(app, 0, sizeof(*app));
	if (apdu_select(target, aid, aid_length, &fci) != 0 || fci.sw != 0x9000) {
		return 0;
	}
	hex_string(aid, aid_length, app->aid, sizeof(app->aid));
	if (tlv_find(fci.data, fci.length, 0x50, &t)) {
		text_of(t.value, t.length, app->label, sizeof(app->label));
	}
	if (tlv_find(fci.data, fci.length, 0x9f38, &t)) {
		n = pdol_data(t.value, t.length, terminal, gpo + 7, 253);       /* (Lc = n + 2 is one byte) */
	}
	gpo[0] = 0x80, gpo[1] = 0xa8, gpo[2] = 0x00, gpo[3] = 0x00, gpo[4] = (uint8_t)(n + 2), gpo[5] = 0x83;
	gpo[6] = (uint8_t)n;
	gpo[7 + n] = 0x00;
	if (apdu(target, gpo, 8 + n, &a) != 0 || a.sw != 0x9000) {
		app->gpo_sw = a.sw;
	} else {
		uint8_t afl[64];
		size_t afl_length = 0;

		app->gpo_sw = 0x9000;
		if (tlv_find(a.data, a.length, 0x80, &t) && t.length >= 2) {        /* format 1: AIP, AFL */
			afl_length = t.length - 2 < sizeof(afl) ? t.length - 2 : sizeof(afl);
			memcpy(afl, t.value + 2, afl_length);
		} else if (tlv_find(a.data, a.length, 0x94, &t)) {                 /* format 2 */
			afl_length = t.length < sizeof(afl) ? t.length : sizeof(afl);
			memcpy(afl, t.value, afl_length);
		}
		take_elements(info, a.data, a.length, app->pan, sizeof(app->pan), app->expiry, sizeof(app->expiry),
		    app->name, sizeof(app->name));
		/* the records the AFL names: (SFI << 3, first, last, how many are signed) each */
		for (size_t i = 0; i + 4 <= afl_length; i += 4) {
			for (uint8_t r = afl[i + 1]; r <= afl[i + 2] && r != 0; r++) {
				struct apdu_answer rec;

				if (apdu_read_record(target, afl[i] >> 3, r, &rec) == 0 && rec.sw == 0x9000) {
					take_elements(info, rec.data, rec.length, app->pan, sizeof(app->pan), app->expiry,
					    sizeof(app->expiry), app->name, sizeof(app->name));
				}
			}
		}
	}
	if (info->record_count == 0) {
		read_log(target, fci.data, fci.length, info);
	}
	return 1;
}

/*
 * A card may carry several payment applications (a debit card: a domestic network beside Visa or Mastercard; a Chinese one: UnionPay
 * debit and credit) -- every one the PPSE lists is read, in its order; without a PPSE, every known AID that answers.
 */
static int
probe(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info)
{
	static const uint8_t ppse[] = "2PAY.SYS.DDF01";
	struct apdu_answer a;
	uint8_t aids[8][16], aid_lengths[8];
	int aid_count = 0, app_count = 0, first = -1;
	struct emv_app apps[8];
	struct tlv t;

	/* which payment applications: the PPSE's directory (61 entries with their 4F), else the known AIDs */
	if (apdu_select(target, ppse, sizeof(ppse) - 1, &a) == 0 && a.sw == 0x9000) {
		struct tlv dir;

		if (tlv_find(a.data, a.length, 0xbf0c, &dir)) {
			const uint8_t *p = dir.value, *end = dir.value + dir.length;
			struct tlv entry;

			while (tlv_next(&p, end, &entry) == 1 && aid_count < 8) {
				if (entry.tag == 0x61 && tlv_find(entry.value, entry.length, 0x4f, &t) && t.length <= 16) {
					memcpy(aids[aid_count], t.value, t.length);
					aid_lengths[aid_count++] = (uint8_t)t.length;
				}
			}
		}
	}
	if (aid_count == 0) {
		for (size_t i = 0; i < sizeof(known_aids) / sizeof(known_aids[0]) && aid_count < 8; i++) {
			memcpy(aids[aid_count], known_aids[i].aid, known_aids[i].length);
			aid_lengths[aid_count++] = known_aids[i].length;
		}
	}
	for (int i = 0; i < aid_count; i++) {
		if (read_app(target, terminal, aids[i], aid_lengths[i], &apps[app_count], info)) {
			if (first < 0 && apps[app_count].pan[0]) {
				first = app_count;
			}
			app_count++;
		}
	}
	if (app_count == 0) {
		return 0;                       /* no payment application: not a bank card */
	}
	info->kind = CARD_BANK;
	snprintf(info->reader, sizeof(info->reader), "emv");
	/* the issuer: the networks, in the card's order ("eftpos + Visa"); one this table does not know ("Bank card")
	   only if no other is known (12-05: a Mastercard with A000000010 beside its A000000004 read "Bank card +
	   Mastercard") */
	int known = 0;

	for (int i = 0; i < app_count; i++) {
		known += strcmp(scheme_of(apps[i].aid), "Bank card") != 0;
	}
	for (int i = 0, n = 0; i < app_count; i++) {
		const char *scheme = scheme_of(apps[i].aid);

		if (known > 0 && strcmp(scheme, "Bank card") == 0) {
			continue;
		}
		if (strstr(info->issuer, scheme) == NULL) {
			n += snprintf(info->issuer + n, sizeof(info->issuer) - (size_t)n, "%s%s", n ? " + " : "", scheme);
			if ((size_t)n >= sizeof(info->issuer)) {
				break;
			}
		}
	}
	const struct emv_app *main_app = &apps[first >= 0 ? first : 0];

	snprintf(info->title, sizeof(info->title), "%s", apps[0].label[0] ? apps[0].label : scheme_of(apps[0].aid));
	if (main_app->pan[0]) {
		card_field(info, "Card number", main_app->pan, 1);
	}
	if (main_app->expiry[0]) {
		card_field(info, "Expires", main_app->expiry, 0);
	}
	if (main_app->name[0]) {
		card_field(info, "Cardholder", main_app->name, 0);
	}
	for (int i = 0; i < app_count; i++) {
		char label[24], value[48];

		snprintf(label, sizeof(label), "Application %d", i + 1);
		snprintf(value, sizeof(value), "%s (%s)", apps[i].label[0] ? apps[i].label : scheme_of(apps[i].aid),
		    apps[i].aid);
		card_field(info, label, value, 0);
		if (apps[i].pan[0] && strcmp(apps[i].pan, main_app->pan) != 0) {
			snprintf(label, sizeof(label), "Number (app %u)", (unsigned)(i + 1) % 10u);
			card_field(info, label, apps[i].pan, 1);
		}
	}
	if (first < 0) {
		if (apps[0].gpo_sw != 0x9000) {
			snprintf(info->error, sizeof(info->error), "the card refused GET PROCESSING OPTIONS (%04X)",
			    apps[0].gpo_sw);
		} else {
			snprintf(info->error, sizeof(info->error), "no card number in what the card gave");
		}
		return -1;
	}
	return 1;
}

const struct card_reader card_reader_emv = { "emv", NFC_TECH_ISO_DEP, probe };
