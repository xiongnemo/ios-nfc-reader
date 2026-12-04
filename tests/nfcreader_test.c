/*
 * nfcreader_test.c -- NFC Reader's card library against simulated cards (wsl/nfcreader-test.sh). -v prints each card
 * the way the app will list it.
 *
 * A simulated card is a list of rules, first match wins: a command prefix and the answer (SW1 SW2 included). Both in
 * a small notation: hex bytes, "ASCII", and TAG[...] where the brackets become the BER length of what is inside.
 * Anything no rule matches is answered 6A82 (file not found). Card numbers are the networks' public test numbers.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "apdu.h"
#include "card.h"
#include "stations.h"
#include "tlv.h"

static int checks, failed, verbose;

#define CHECK(cond, ...)                                                                \
	do {                                                                            \
		checks++;                                                               \
		if (!(cond)) {                                                          \
			failed++;                                                       \
			printf("FAIL %s:%d: ", __FILE__, __LINE__);                     \
			printf(__VA_ARGS__);                                            \
			printf("\n");                                                   \
		}                                                                       \
	} while (0)

/* --- the notation --- */

static int
hex_value(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

static size_t
put_length(uint8_t *out, size_t length)
{
	if (length < 0x80) {
		out[0] = (uint8_t)length;
		return 1;
	}
	if (length < 0x100) {
		out[0] = 0x81, out[1] = (uint8_t)length;
		return 2;
	}
	out[0] = 0x82, out[1] = (uint8_t)(length >> 8), out[2] = (uint8_t)length;
	return 3;
}

static size_t
spec_parse(const char **s, uint8_t *out, size_t capacity)
{
	size_t n = 0;

	while (**s && **s != ']') {
		char c = **s;

		if (c == ' ') {
			(*s)++;
		} else if (c == '"') {
			for ((*s)++; **s && **s != '"'; (*s)++) {
				out[n++] = (uint8_t)**s;
			}
			(*s)++;
		} else if (c == '[') {
			uint8_t inner[1024];
			size_t m;

			(*s)++;
			m = spec_parse(s, inner, sizeof(inner));
			if (**s != ']') {
				fprintf(stderr, "spec: no ]\n");
				exit(2);
			}
			(*s)++;
			n += put_length(out + n, m);
			memcpy(out + n, inner, m);
			n += m;
		} else {
			int hi = hex_value(c), lo = hex_value((*s)[1]);

			if (hi < 0 || lo < 0) {
				fprintf(stderr, "spec: bad hex at \"%s\"\n", *s);
				exit(2);
			}
			out[n++] = (uint8_t)(hi << 4 | lo);
			*s += 2;
		}
		if (n > capacity - 8) {
			fprintf(stderr, "spec: too long\n");
			exit(2);
		}
	}
	return n;
}

static size_t
spec(const char *text, uint8_t *out, size_t capacity)
{
	return spec_parse(&text, out, capacity);
}

/* --- the simulated card --- */

struct rule {
	const char *command;            /* a prefix of the command */
	const char *answer;
};

#define SIM_LOG 64

struct sim {
	const struct rule *rules;
	int sent;
	uint8_t log[SIM_LOG][300];
	size_t log_length[SIM_LOG];
};

static int
sim_transceive(void *ctx, const uint8_t *command, size_t length, uint8_t *answer, size_t capacity, size_t *got)
{
	struct sim *sim = ctx;
	const char *reply = "6A82";

	if (sim->sent < SIM_LOG && length <= sizeof(sim->log[0])) {
		memcpy(sim->log[sim->sent], command, length);
		sim->log_length[sim->sent] = length;
	}
	sim->sent++;
	for (const struct rule *r = sim->rules; r != NULL && r->command != NULL; r++) {
		uint8_t prefix[300];
		size_t n = spec(r->command, prefix, sizeof(prefix));

		if (n <= length && memcmp(prefix, command, n) == 0) {
			reply = r->answer;
			break;
		}
	}
	uint8_t bytes[1100];
	size_t n = spec(reply, bytes, sizeof(bytes));

	if (n > capacity) {
		return -1;
	}
	memcpy(answer, bytes, n);
	*got = n;
	return 0;
}

/* whether the card was sent exactly this command */
static int
sim_was_sent(const struct sim *sim, const char *command)
{
	uint8_t bytes[300];
	size_t n = spec(command, bytes, sizeof(bytes));

	for (int i = 0; i < sim->sent && i < SIM_LOG; i++) {
		if (sim->log_length[i] == n && memcmp(sim->log[i], bytes, n) == 0) {
			return 1;
		}
	}
	return 0;
}

static void
sim_dump(const struct sim *sim)
{
	for (int i = 0; i < sim->sent && i < SIM_LOG; i++) {
		char hex[620];

		hex_string(sim->log[i], sim->log_length[i], hex, sizeof(hex));
		printf("    > %s\n", hex);
	}
}

static struct nfc_target
target_of(struct sim *sim, unsigned tech)
{
	struct nfc_target t = { tech, { 0x04, 0x11, 0x22, 0x33 }, 4, sim_transceive, sim };

	return t;
}

static const struct nfc_terminal terminal_default = { { 0x26, 0x12, 0x04 }, { 0xde, 0xad, 0xbe, 0xef }, 0, 0 };

static void
print_card(const char *name, int got, const struct card_info *info)
{
	static const char *kinds[] = { "unknown", "bank", "transit", "tag" };

	if (!verbose) {
		return;
	}
	printf("--- %s: card_read %d, %s card, module \"%s\"\n", name, got, kinds[info->kind], info->reader);
	printf("    %s (%s)\n", info->title, info->issuer);
	for (int i = 0; i < info->field_count; i++) {
		char masked[80];

		if (info->field[i].sensitive) {
			card_mask_number(info->field[i].value, masked, sizeof(masked));
		}
		printf("    %-12s %s\n", info->field[i].label, info->field[i].sensitive ? masked : info->field[i].value);
	}
	if (info->has_balance) {
		int digits = card_currency_digits(info->balance_currency);

		printf("    balance      %s %.*f\n", card_currency(info->balance_currency), digits,
		    (double)info->balance / (digits ? 100 : 1));
	}
	for (int i = 0; i < info->record_count; i++) {
		const struct card_record *r = &info->record[i];
		char amount[24] = "        ?", after[24] = "";
		int digits = card_currency_digits(r->currency);

		if (!r->amount_unknown) {
			snprintf(amount, sizeof(amount), "%+9.*f", digits, (double)r->amount / (digits ? 100 : 1));
		}
		if (r->has_balance_after) {
			snprintf(after, sizeof(after), " (then %lld)", (long long)r->balance_after);
		}
		printf("    %s %-8s %s %s  %-22s %s%s\n", r->date, r->time, amount, card_currency(r->currency), r->what,
		    r->place, after);
	}
	if (info->error[0]) {
		printf("    error: %s\n", info->error);
	}
}

static int
field_is(const struct card_info *info, const char *label, const char *value)
{
	const char *v = card_field_value(info, label);

	return v != NULL && strcmp(v, value) == 0;
}

static int
field_sensitive(const struct card_info *info, const char *label)
{
	for (int i = 0; i < info->field_count; i++) {
		if (strcmp(info->field[i].label, label) == 0) {
			return info->field[i].sensitive;
		}
	}
	return -1;
}

/* --- the cards --- */

/* a Visa card the usual way: PPSE, SELECT, GPO with a PDOL (format 2, track 2 in it), one record */
static const struct rule visa[] = {
	{ "00A404000E \"2PAY.SYS.DDF01\" 00",
	  "6F[84[\"2PAY.SYS.DDF01\"] A5[BF0C[61[4F[A0000000031010] 50[\"VISA\"] 87[01]]]]] 9000" },
	{ "00A4040007 A0000000031010 00",
	  "6F[84[A0000000031010] A5[50[\"VISA CREDIT\"] 87[01] "
	  "9F38[9F6604 9F0206 9F0306 9F1A02 9505 5F2A02 9A03 9C01 9F3704]]] 9000" },
	{ "80A80000",
	  "77[82[2000] 94[08010100] 57[4111111111111111D28122010000000000000F] 5F20[\"CARDHOLDER/TEST\"] "
	  "9F26[0102030405060708] 9F36[0001]] 9000" },
	{ "00B2010C", "70[5A[4111111111111111] 5F24[281231] 5F25[230101]] 9000" },
	{ NULL, NULL },
};

static void
test_visa(void)
{
	struct sim sim = { visa, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("Visa", got, &info);
	CHECK(got == 1, "visa: card_read %d (%s)", got, info.error);
	CHECK(info.kind == CARD_BANK, "visa: kind %d", info.kind);
	CHECK(strcmp(info.reader, "emv") == 0, "visa: reader %s", info.reader);
	CHECK(strcmp(info.issuer, "Visa") == 0, "visa: issuer %s", info.issuer);
	CHECK(strcmp(info.title, "VISA CREDIT") == 0, "visa: title %s", info.title);
	CHECK(field_is(&info, "Card number", "4111111111111111"), "visa: number %s",
	    card_field_value(&info, "Card number") ?: "(none)");
	CHECK(field_sensitive(&info, "Card number") == 1, "visa: the number is not marked sensitive");
	CHECK(field_is(&info, "Expires", "12/28"), "visa: expires %s", card_field_value(&info, "Expires") ?: "(none)");
	CHECK(field_is(&info, "Cardholder", "CARDHOLDER/TEST"), "visa: name %s",
	    card_field_value(&info, "Cardholder") ?: "(none)");
	CHECK(field_is(&info, "Application 1", "VISA CREDIT (A0000000031010)"), "visa: application %s", card_field_value(&info, "Application 1") ?: "");
	CHECK(info.record_count == 0, "visa: %d records from a card with no log", info.record_count);
	/* the PDOL filled: TTQ, amount 0, other amount 0, country 0840, TVR 0, currency 0840, date, type 0, UN */
	CHECK(sim_was_sent(&sim, "80A8000023 8321 36004000 000000000000 000000000000 0840 0000000000 0840 261204 00 "
	    "DEADBEEF 00"), "visa: GPO not as expected");
	CHECK(sim_was_sent(&sim, "00B2010C00"), "visa: AFL record 1 of SFI 1 not read");
	/* the PPSE was enough: no known-AID guessing */
	CHECK(!sim_was_sent(&sim, "00A4040007 A0000000041010 00"), "visa: tried Mastercard's AID too");
	for (int i = 0; i < info.field_count; i++) {
		CHECK(strstr(info.field[i].value, "0102030405060708") == NULL, "visa: the cryptogram is in a field");
	}
	if (verbose) {
		sim_dump(&sim);
	}
}

/* a UnionPay card without a PPSE: found by its AID; GPO format 1; records in two files; a log of two */
static const struct rule unionpay[] = {
	{ "00A4040008 A000000333010101 00",
	  "6F[84[A000000333010101] A5[50[\"PBOC DEBIT\"] 87[01] 9F38[9F7A01 9F0206 5F2A02] BF0C[9F4D[0B0A]]]] 9000" },
	{ "80A80000", "80[7C00 08010100 10010200] 9000" },
	{ "00B2010C", "70[57[6250946000000016D30122200000000000000F]] 9000" },
	{ "00B20114", "70[5A[6250946000000016] 5F24[301231] 5F20[\"ZHANG/SAN\"]] 9000" },
	{ "00B20214", "70[9F08[0030]] 9000" },
	{ "80CA9F4F00", "9F4F[9A03 9F2103 9F0206 9F0306 9F1A02 5F2A02 9F4E14 9C01 9F3602] 9000" },
	{ "00B2015C", "261201 123456 000000001234 000000000000 0156 0156 \"TEST SHOP           \" 00 0010 9000" },
	{ "00B2025C", "261130 080000 000000000500 000000000000 0156 0156 \"REFUND DESK         \" 20 000F 9000" },
	{ NULL, NULL },
};

static void
test_unionpay(void)
{
	struct sim sim = { unionpay, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_B);
	struct nfc_terminal terminal = terminal_default;
	struct card_info info;
	int got;

	terminal.currency = 0x0156;
	got = card_read(&t, &terminal, &info);
	print_card("UnionPay", got, &info);
	CHECK(got == 1, "unionpay: card_read %d (%s)", got, info.error);
	CHECK(strcmp(info.issuer, "UnionPay") == 0, "unionpay: issuer %s", info.issuer);
	CHECK(strcmp(info.title, "PBOC DEBIT") == 0, "unionpay: title %s", info.title);
	CHECK(field_is(&info, "Card number", "6250946000000016"), "unionpay: number");
	CHECK(field_is(&info, "Expires", "12/30"), "unionpay: expires %s", card_field_value(&info, "Expires") ?: "");
	CHECK(field_is(&info, "Cardholder", "ZHANG/SAN"), "unionpay: name");
	CHECK(sim_was_sent(&sim, "80A800000B 8309 00 000000000000 0156 00"), "unionpay: GPO not as expected");
	CHECK(sim_was_sent(&sim, "00B2011400") && sim_was_sent(&sim, "00B2021400"), "unionpay: SFI 2 not read");
	CHECK(info.record_count == 2, "unionpay: %d records", info.record_count);
	if (info.record_count == 2) {
		const struct card_record *a = &info.record[0], *b = &info.record[1];

		CHECK(strcmp(a->date, "2026-12-01") == 0 && strcmp(a->time, "12:34:56") == 0, "unionpay: %s %s", a->date,
		    a->time);
		CHECK(a->amount == -1234 && a->currency == 156, "unionpay: amount %lld currency %u", (long long)a->amount,
		    a->currency);
		CHECK(strcmp(a->what, "purchase") == 0 && strcmp(a->place, "TEST SHOP") == 0, "unionpay: %s at \"%s\"",
		    a->what, a->place);
		CHECK(b->amount == 500 && strcmp(b->what, "refund") == 0, "unionpay: second %lld %s", (long long)b->amount,
		    b->what);
	}
	CHECK(sim_was_sent(&sim, "00B2035C00"), "unionpay: the log was not read to its end");
	if (verbose) {
		sim_dump(&sim);
	}
}

/* two applications, one of a network the table does not know (as a real Mastercard's A000000010 beside A000000004,
 * 12-05): the issuer names only the known one */
static const struct rule two_networks[] = {
	{ "00A404000E", "6F[84[\"2PAY.SYS.DDF01\"] A5[BF0C[61[4F[A0000000108888] 87[01]] 61[4F[A0000000041010] 87[02]]]]] 9000" },
	{ "00A4040007 A0000000108888", "6F[84[A0000000108888] A5[50[\"Mastercard\"]]] 9000" },
	{ "00A4040007 A0000000041010", "6F[84[A0000000041010] A5[50[\"Mastercard\"]]] 9000" },
	{ "80A80000", "77[94[08010100] 57[5555555555554444D30092010000000000000F]] 9000" },
	{ "00B2010C", "70[5F24[300930]] 9000" },
	{ NULL, NULL },
};

static void
test_two_networks(void)
{
	struct sim sim = { two_networks, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("Mastercard, two applications", got, &info);
	CHECK(got == 1 && strcmp(info.issuer, "Mastercard") == 0, "two networks: %d, issuer \"%s\"", got, info.issuer);
	CHECK(field_is(&info, "Application 2", "Mastercard (A0000000041010)"), "two networks: application 2 %s",
	    card_field_value(&info, "Application 2") ?: "");
}

/* a Mastercard that refuses GPO: still a bank card, but read failed */
static const struct rule mastercard_refusing[] = {
	{ "00A404000E", "6F[84[\"2PAY.SYS.DDF01\"] A5[BF0C[61[4F[A0000000041010] 87[01]]]]] 9000" },
	{ "00A4040007 A0000000041010", "6F[84[A0000000041010] A5[50[\"MASTERCARD\"]]] 9000" },
	{ "80A80000", "6985" },
	{ NULL, NULL },
};

static void
test_refused(void)
{
	struct sim sim = { mastercard_refusing, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("Mastercard, GPO refused", got, &info);
	CHECK(got == -1, "refused: card_read %d", got);
	CHECK(info.kind == CARD_BANK && strcmp(info.issuer, "Mastercard") == 0, "refused: %d %s", info.kind,
	    info.issuer);
	CHECK(strstr(info.error, "6985") != NULL, "refused: error \"%s\"", info.error);
	CHECK(sim_was_sent(&sim, "80A80000 02 8300 00"), "refused: GPO without a PDOL not as expected");
}

/* a T-Union card: public data, balance, two records and an empty slot */
static const struct rule tunion[] = {
	{ "00A4040008 A000000632010105 00", "6F[84[A000000632010105] A5[9F08[02]]] 9000" },
	{ "00B0950000", "02904910FFFFFFFF 02 01 03104490000001234567 20230101 20330101 0000 9000" },
	{ "805C000204", "00002710 9000" },
	{ "00B201C4", "0005 000000 000000C8 09 310000123456 20261204 083015 9000" },
	{ "00B202C4", "0004 000000 00002710 02 000000000001 20261201 190000 9000" },
	{ "00B203C4", "0000 000000 00000000 00 000000000000 00000000 000000 9000" },
	{ NULL, NULL },
};

static void
test_tunion(void)
{
	struct sim sim = { tunion, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("T-Union", got, &info);
	CHECK(got == 1, "t-union: card_read %d (%s)", got, info.error);
	CHECK(info.kind == CARD_TRANSIT && strcmp(info.reader, "t-union") == 0, "t-union: kind %d reader %s", info.kind,
	    info.reader);
	CHECK(info.has_balance && info.balance == 10000 && info.balance_currency == 156, "t-union: balance %lld",
	    (long long)info.balance);
	CHECK(field_is(&info, "Card number", "3104490000001234567"), "t-union: number %s",
	    card_field_value(&info, "Card number") ?: "");
	CHECK(field_is(&info, "Valid from", "2023-01-01") && field_is(&info, "Valid to", "2033-01-01"),
	    "t-union: dates");
	CHECK(info.record_count == 2, "t-union: %d records", info.record_count);
	if (info.record_count == 2) {
		const struct card_record *a = &info.record[0], *b = &info.record[1];

		CHECK(a->amount == -200 && strcmp(a->what, "ride") == 0, "t-union: first %lld %s", (long long)a->amount,
		    a->what);
		CHECK(strcmp(a->date, "2026-12-04") == 0 && strcmp(a->time, "08:30:15") == 0, "t-union: %s %s", a->date,
		    a->time);
		CHECK(strcmp(a->place, "terminal 310000123456") == 0, "t-union: place %s", a->place);
		CHECK(b->amount == 10000 && strcmp(b->what, "top-up") == 0, "t-union: second %lld %s",
		    (long long)b->amount, b->what);
	}
	CHECK(sim_was_sent(&sim, "00B204C400"), "t-union: stopped before the card did");
	/* a transit card is not tried as a bank card */
	CHECK(!sim_was_sent(&sim, "00A404000E \"2PAY.SYS.DDF01\" 00"), "t-union: the EMV module ran too");
}

/* T-Union with a negative balance (the overdraft in use) */
static const struct rule tunion_overdrawn[] = {
	{ "00A4040008 A000000632010105", "9000" },
	{ "805C000204", "FFFFFFCE 9000" },
	{ NULL, NULL },
};

static void
test_tunion_overdrawn(void)
{
	struct sim sim = { tunion_overdrawn, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("T-Union, overdrawn", got, &info);
	CHECK(got == 1 && info.has_balance && info.balance == -50, "overdrawn: %d balance %lld", got,
	    (long long)info.balance);
}

static void
test_unknown(void)
{
	static const struct rule none[] = { { NULL, NULL } };
	struct sim sim = { none, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("an unknown ISO-DEP card", got, &info);
	CHECK(got == 0 && info.kind == CARD_UNKNOWN, "unknown: card_read %d kind %d", got, info.kind);
	CHECK(info.error[0] != 0, "unknown: no error text");
	/* an ISO 15693 tag: no module speaks it yet, so nothing is sent at all */
	sim.sent = 0;
	t = target_of(&sim, NFC_TECH_ISO15693);
	got = card_read(&t, &terminal_default, &info);
	CHECK(got == 0 && sim.sent == 0, "iso15693: card_read %d, %d commands sent", got, sim.sent);
}

/* --- DESFire: Opal, Myki --- */

static void
put_bits(uint8_t v[16], unsigned at, unsigned count, uint32_t x)
{
	for (unsigned i = 0; i < count; i++) {
		unsigned bit = at + i;

		if ((x >> (count - 1 - i)) & 1) {
			v[bit / 8] |= (uint8_t)(0x80 >> (bit % 8));
		}
	}
}

/* Opal's file 7 as the card holds it (the fields packed from the top bit, then the 16 bytes reversed) */
static void
opal_file(char *answer, size_t size, int32_t balance_cents)
{
	uint8_t v[16] = { 0 }, file[16];
	char hex[40];

	put_bits(v, 0, 16, 0x1234);             /* checksum */
	put_bits(v, 16, 4, 3);                  /* weekly trips */
	put_bits(v, 20, 1, 1);                  /* auto top-up */
	put_bits(v, 21, 4, 1);                  /* last action: tap on */
	put_bits(v, 25, 3, 2);                  /* mode: bus */
	put_bits(v, 28, 11, 8 * 60 + 15);       /* 08:15 */
	put_bits(v, 39, 15, 17139);             /* 2026-12-04: 46 * 365 + 12 leap days + 337 */
	put_bits(v, 54, 21, (uint32_t)balance_cents & 0x1fffff);
	put_bits(v, 75, 16, 42);                /* tap counter */
	put_bits(v, 92, 4, 7);                  /* last digit */
	put_bits(v, 96, 32, 12345678);          /* serial */
	for (int i = 0; i < 16; i++) {
		file[i] = v[15 - i];
	}
	hex_string(file, 16, hex, sizeof(hex));
	snprintf(answer, size, "%s 9100", hex);
}

static void
test_opal(void)
{
	char answer[64];
	struct rule opal[] = {
		{ "905A000003 314553 00", "9100" },
		{ "90BD000007 07 000000 100000 00", answer },
		{ NULL, NULL },
	};
	struct sim sim = { opal, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got;

	opal_file(answer, sizeof(answer), 1550);
	got = card_read(&t, &terminal_default, &info);
	print_card("Opal", got, &info);
	CHECK(got == 1 && strcmp(info.reader, "opal") == 0 && info.kind == CARD_TRANSIT, "opal: %d %s", got, info.reader);
	CHECK(field_is(&info, "Card number", "3085 2201 2345 6787"), "opal: number %s",
	    card_field_value(&info, "Card number") ?: "");
	CHECK(info.has_balance && info.balance == 1550 && info.balance_currency == 36, "opal: balance %lld",
	    (long long)info.balance);
	CHECK(field_is(&info, "Weekly trips", "3") && field_is(&info, "Auto top-up", "on") &&
	    field_is(&info, "Tap counter", "42"), "opal: fields");
	CHECK(info.record_count == 1, "opal: %d records", info.record_count);
	if (info.record_count == 1) {
		const struct card_record *r = &info.record[0];

		CHECK(strcmp(r->date, "2026-12-04") == 0 && strcmp(r->time, "08:15") == 0, "opal: %s %s", r->date,
		    r->time);
		CHECK(strcmp(r->what, "tap on") == 0 && strcmp(r->place, "bus") == 0 && r->amount_unknown,
		    "opal: %s %s", r->what, r->place);
	}
	opal_file(answer, sizeof(answer), -250);        /* (a negative balance: 21-bit two's complement) */
	got = card_read(&t, &terminal_default, &info);
	CHECK(got == 1 && info.balance == -250, "opal: negative balance %lld", (long long)info.balance);
}

static const struct rule myki[] = {
	{ "905A000003 F010F2 00", "9100" },
	{ "905A000003 0011F2 00", "9100" },
	{ "90BD000007 0F 000000 000000 00", "C9B40400 4E61BC00 91AF" },        /* 308425, 12345678; more follows */
	{ "90AF000000", "0000000000000000 9100" },
	{ NULL, NULL },
};

static void
test_myki(void)
{
	struct sim sim = { myki, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct card_info info;
	int got = card_read(&t, &terminal_default, &info);

	print_card("Myki", got, &info);
	CHECK(got == 1 && strcmp(info.reader, "myki") == 0, "myki: %d %s", got, info.reader);
	CHECK(field_is(&info, "Card number", "308425123456780"), "myki: number %s",
	    card_field_value(&info, "Card number") ?: "");
	CHECK(!info.has_balance && info.record_count == 0, "myki: a balance or records from a locked card");
	CHECK(sim_was_sent(&sim, "90AF000000"), "myki: the second frame was not asked for");
}

/* --- FeliCa: Japan IC --- */

#define IDM "0102030405060708"

static struct nfc_target
felica_target(struct sim *sim)
{
	struct nfc_target t = { NFC_TECH_FELICA, { 1, 2, 3, 4, 5, 6, 7, 8 }, 8, sim_transceive, sim };

	return t;
}

/* Request Service's answer: key version 0001 for the services of card `present` (its place in the module's list) */
static void
versions_answer(char *out, size_t size, int present)
{
	size_t n = (size_t)snprintf(out, size, "03 " IDM " 14");

	for (int i = 0; i < 20; i++) {
		n += (size_t)snprintf(out + n, size - n, i / 2 == present ? " 0100" : " FFFF");
	}
}

static void
test_suica(void)
{
	char versions[160];
	struct rule suica[] = {
		{ "0C " IDM, "0D " IDM " 02 0003 FE00" },
		{ "02 " IDM " 14", versions },
		/* newest first: a ride (01-02 -> 03-04), a top-up at a ticket machine, a ride in area 1, an empty block */
		{ "06 " IDM " 01 0F09 01 8000", "07 " IDM " 0000 01  16 01 0000 3584 0102 0304 D204 000005 00" },
		{ "06 " IDM " 01 0F09 01 8001", "07 " IDM " 0000 01  08 02 0000 3581 0102 0000 7805 000004 00" },
		{ "06 " IDM " 01 0F09 01 8002", "07 " IDM " 0000 01  16 01 0000 357E 0506 0102 9001 000003 40" },
		{ "06 " IDM " 01 0F09 01 8003", "07 " IDM " 0000 01  00000000000000000000000000000000" },
		{ "06 " IDM " 01 0F09 01 80", "07 " IDM " 01A8" },
		{ NULL, NULL },
	};
	struct sim sim = { suica, 0, { { 0 } }, { 0 } };
	struct nfc_target t = felica_target(&sim);
	struct card_info info;
	int got;

	versions_answer(versions, sizeof(versions), 0);
	got = card_read(&t, &terminal_default, &info);
	print_card("Suica", got, &info);
	CHECK(got == 1 && strcmp(info.reader, "japan-ic") == 0, "suica: %d %s (%s)", got, info.reader, info.error);
	CHECK(strcmp(info.title, "Suica") == 0 && strcmp(info.issuer, "JR East") == 0, "suica: %s / %s", info.title,
	    info.issuer);
	CHECK(info.has_balance && info.balance == 1234 && info.balance_currency == 392, "suica: balance %lld",
	    (long long)info.balance);
	CHECK(field_is(&info, "FeliCa IDm", IDM), "suica: IDm");
	CHECK(info.record_count == 3, "suica: %d records", info.record_count);
	if (info.record_count == 3) {
		const struct card_record *a = &info.record[0], *b = &info.record[1], *c = &info.record[2];

		CHECK(strcmp(a->date, "2026-12-04") == 0 && a->amount == -166 && !a->amount_unknown &&
		    a->has_balance_after && a->balance_after == 1234, "suica: first %s %lld", a->date, (long long)a->amount);
		CHECK(strcmp(a->what, "ride") == 0 && strcmp(a->place, "area 0: 01-02 -> 03-04") == 0, "suica: %s, %s",
		    a->what, a->place);
		CHECK(strcmp(b->date, "2026-12-01") == 0 && b->amount == 1000 && strcmp(b->what, "top-up") == 0 &&
		    strcmp(b->place, "area 0 line 01 station 02") == 0, "suica: second %s %lld %s %s", b->date,
		    (long long)b->amount, b->what, b->place);
		CHECK(strcmp(c->date, "2026-11-30") == 0 && c->amount_unknown && strcmp(c->place, "area 1: 05-06 -> 01-02")
		    == 0, "suica: third %s %s", c->date, c->place);
	}
	CHECK(sim_was_sent(&sim, "06 " IDM " 01 0F09 01 8004"), "suica: stopped before the card did");
}

static void
test_icoca(void)
{
	char versions[160];
	struct rule icoca[] = {
		{ "0C " IDM, "0D " IDM " 01 0003" },
		{ "02 " IDM " 14", versions },
		/* a shop purchase at 13:45 in area 2 */
		{ "06 " IDM " 01 0F09 01 8000", "07 " IDM " 0000 01  C7 46 0000 3584 6DA0 0000 E803 000009 80" },
		/* a sale at another console (as on a real ICOCA, 12-05): a purchase, not a station pair */
		{ "06 " IDM " 01 0F09 01 8001", "07 " IDM " 0000 01  C9 46 0000 3581 BF60 07D8 6004 000008 00" },
		{ "06 " IDM " 01 0F09 01 80", "07 " IDM " 01A8" },
		{ NULL, NULL },
	};
	struct sim sim = { icoca, 0, { { 0 } }, { 0 } };
	struct nfc_target t = felica_target(&sim);
	struct card_info info;
	int got;

	versions_answer(versions, sizeof(versions), 1);
	got = card_read(&t, &terminal_default, &info);
	print_card("ICOCA", got, &info);
	CHECK(got == 1 && strcmp(info.title, "ICOCA") == 0 && strcmp(info.issuer, "JR West") == 0, "icoca: %d %s",
	    got, info.title);
	CHECK(info.balance == 1000 && info.record_count == 2, "icoca: balance %lld, %d records",
	    (long long)info.balance, info.record_count);
	if (info.record_count == 2) {
		const struct card_record *r = &info.record[0], *s = &info.record[1];

		CHECK(strcmp(r->time, "13:45") == 0 && strcmp(r->what, "purchase") == 0 && strcmp(r->place, "shop") == 0 &&
		    r->amount == 1000 - 1120, "icoca: %s %s %s %lld", r->time, r->what, r->place, (long long)r->amount);
		CHECK(strcmp(s->what, "purchase") == 0 && strcmp(s->place, "shop") == 0 && s->time[0] == 0 &&
		    s->amount_unknown, "icoca: the other console's sale: %s at \"%s\" (time \"%s\")", s->what, s->place,
		    s->time);
	}
	/* a FeliCa card of another system (Octopus: 8008): not this module's */
	{
		static const struct rule octopus[] = { { "0C " IDM, "0D " IDM " 01 8008" }, { NULL, NULL } };
		struct sim other = { octopus, 0, { { 0 } }, { 0 } };

		t = felica_target(&other);
		got = card_read(&t, &terminal_default, &info);
		CHECK(got == 0, "octopus: card_read %d", got);
	}
}

/* 6C xx (resend with that Le) and 61 xx (GET RESPONSE, twice) */
static const struct rule follow_ups[] = {
	{ "00B2010C00", "6C10" },
	{ "00B2010C10", "000102030405060708090A0B0C0D0E0F 9000" },
	{ "00A4040002 3F00", "6105" },
	{ "00C0000005", "0102030405 6103" },
	{ "00C0000003", "060708 9000" },
	{ NULL, NULL },
};

static void
test_apdu(void)
{
	struct sim sim = { follow_ups, 0, { { 0 } }, { 0 } };
	struct nfc_target t = target_of(&sim, NFC_TECH_ISO_DEP_A);
	struct apdu_answer a;
	static const uint8_t mf[2] = { 0x3f, 0x00 };
	char hex[64];

	CHECK(apdu_read_record(&t, 1, 1, &a) == 0 && a.sw == 0x9000 && a.length == 16 && a.data[15] == 0x0f,
	    "6C: sw %04X length %zu", a.sw, a.length);
	CHECK(apdu_select(&t, mf, 2, &a) == 0 && a.sw == 0x9000 && a.length == 8, "61: sw %04X length %zu", a.sw,
	    a.length);
	hex_string(a.data, a.length, hex, sizeof(hex));
	CHECK(strcmp(hex, "0102030405060708") == 0, "61: data %s", hex);
	hex_string(a.data, a.length, hex, 5);   /* too small: whole bytes only, terminated */
	CHECK(strcmp(hex, "0102") == 0, "hex_string into 5: \"%s\"", hex);
}

static void
test_mask(void)
{
	char out[80], small[10];

	card_mask_number("4111111111111111", out, sizeof(out));
	CHECK(strcmp(out, "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 \xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80"
	    "\xa2 \xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2 1111") == 0, "mask 16: %s", out);
	card_mask_number("6212345678901234567", out, sizeof(out));
	CHECK(strlen(out) > 8 && strcmp(out + strlen(out) - 5, "4 567") == 0 && strchr(out, '1') == NULL,
	    "mask 19: %s", out);
	card_mask_number("4111111111111111", small, sizeof(small));
	CHECK(strlen(small) < sizeof(small), "mask into 10 bytes: %zu", strlen(small));
	card_mask_number("123", out, sizeof(out));
	CHECK(strcmp(out, "123") == 0, "mask 3: %s", out);
}

static void
test_tlv(void)
{
	uint8_t data[600];
	size_t n = spec("00 FF 9F4D 02 0B0A  70[5F20[\"A\"] A5[9F38[9F6604]]]  DF8101 81 80", data, sizeof(data));
	const uint8_t *p = data, *end;
	struct tlv t;

	memset(data + n, 0x5a, 128);
	end = data + n + 128;
	CHECK(tlv_next(&p, end, &t) == 1 && t.tag == 0x9f4d && t.length == 2 && t.value[0] == 0x0b,
	    "tlv: 9F4D after padding: tag %X", t.tag);
	CHECK(tlv_next(&p, end, &t) == 1 && t.tag == 0x70 && t.constructed, "tlv: 70 constructed");
	CHECK(tlv_next(&p, end, &t) == 1 && t.tag == 0xdf8101 && t.length == 128, "tlv: 3-byte tag, 81 80: %X %zu",
	    t.tag, t.length);
	CHECK(tlv_next(&p, end, &t) == 0, "tlv: not at the end");
	CHECK(tlv_find(data, n + 128, 0x9f38, &t) == 1 && t.length == 3, "tlv: nested 9F38 not found");
	CHECK(tlv_find(data, n + 128, 0x9f39, &t) == 0, "tlv: found a 9F39 that is not there");
	/* a length past the end */
	p = data + 2;
	CHECK(tlv_next(&p, data + 5, &t) == -1, "tlv: a value past the end accepted");
	/* DOL */
	{
		static const uint8_t dol[] = { 0x9f, 0x66, 0x04, 0x9a, 0x03, 0x9f, 0x02 };
		const uint8_t *q = dol;
		uint32_t tag;
		size_t length;

		CHECK(dol_next(&q, dol + sizeof(dol), &tag, &length) == 1 && tag == 0x9f66 && length == 4, "dol: 9F66");
		CHECK(dol_next(&q, dol + sizeof(dol), &tag, &length) == 1 && tag == 0x9a && length == 3, "dol: 9A");
		CHECK(dol_next(&q, dol + sizeof(dol), &tag, &length) == -1, "dol: a cut entry accepted");
	}
}

/* UTF-8 cut short by snprintf: the last, incomplete character taken off */
static void
test_utf8(void)
{
	char s[16];

	memcpy(s, "\xe6\x9d\xb1\xe4\xba", 5);                  /* "東京" cut at 5 bytes: 東 and two bytes of 京 */
	s[5] = 0;
	card_utf8_fit(s);
	CHECK(strcmp(s, "\xe6\x9d\xb1") == 0, "utf8: \"%s\" (%zu bytes)", s, strlen(s));
	snprintf(s, sizeof(s), "%s", "Tokyo");
	card_utf8_fit(s);
	CHECK(strcmp(s, "Tokyo") == 0, "utf8: ASCII changed: %s", s);
	snprintf(s, sizeof(s), "%s", "\xe6\x9d\xb1\xe4\xba\xac");
	card_utf8_fit(s);
	CHECK(strcmp(s, "\xe6\x9d\xb1\xe4\xba\xac") == 0, "utf8: a whole string changed");
}

/* the station table (made by tools/mdst2tab.py from Metrodroid's; its path from tests/run.sh), if given */
static void
test_stations(const char *path)
{
	if (path == NULL) {
		printf("(stations: no table given -- tests/run.sh makes one)\n");
		return;
	}
	CHECK(stations_load(path) == 0 && stations_count() > 6000, "stations: %s not loaded (%zu)", path,
	    stations_count());
	stations_prefer_english(0);
	const char *tokyo = stations_rail(0x00, 0x01, 0x01), *shinbashi = stations_rail(0x00, 0x01, 0x03);

	CHECK(tokyo != NULL && strcmp(tokyo, "\xe6\x9d\xb1\xe4\xba\xac") == 0, "stations: 0-01-01 is \"%s\", not Tokyo",
	    tokyo ? tokyo : "(none)");
	CHECK(shinbashi != NULL && strcmp(shinbashi, "\xe6\x96\xb0\xe6\xa9\x8b") == 0, "stations: 0-01-03 is \"%s\"",
	    shinbashi ? shinbashi : "(none)");
	stations_prefer_english(1);
	tokyo = stations_rail(0x00, 0x01, 0x01);
	CHECK(tokyo != NULL && strncmp(tokyo, "T", 1) == 0, "stations: 0-01-01 in English is \"%s\"", tokyo ? tokyo : "");
	stations_prefer_english(0);
	CHECK(stations_rail(0x00, 0x00, 0x00) == NULL && stations_rail(0xc0, 0xff, 0xff) == NULL,
	    "stations: a code the table lacks named");
	/* the region byte's top two bits are the area: 0x3f still area 0 */
	CHECK(stations_rail(0x3f, 0x01, 0x01) == stations_rail(0x00, 0x01, 0x01), "stations: area from the region byte");
	/* a ride from 01-01 to 01-03 named in a Japan IC record */
	{
		struct rule suica[] = {
			{ "0C " IDM, "0D " IDM " 01 0003" },
			{ "06 " IDM " 01 0F09 01 8000", "07 " IDM " 0000 01  16 01 0000 3584 0101 0103 D204 000005 00" },
			{ "06 " IDM " 01 0F09 01 80", "07 " IDM " 01A8" },
			{ NULL, NULL },
		};
		struct sim sim = { suica, 0, { { 0 } }, { 0 } };
		struct nfc_target t = felica_target(&sim);
		struct card_info info;
		int got = card_read(&t, &terminal_default, &info);

		CHECK(got == 1 && info.record_count == 1 &&
		    strcmp(info.record[0].place, "\xe6\x9d\xb1\xe4\xba\xac \xe2\x86\x92 \xe6\x96\xb0\xe6\xa9\x8b") == 0,
		    "stations: the ride shows \"%s\"", info.record_count ? info.record[0].place : "");
	}
}

int
main(int argc, char **argv)
{
	const char *table = NULL;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-v") == 0) {
			verbose = 1;
		} else {
			table = argv[i];
		}
	}
	test_utf8();
	test_tlv();
	test_apdu();
	test_mask();
	test_visa();
	test_unionpay();
	test_refused();
	test_two_networks();
	test_tunion();
	test_tunion_overdrawn();
	test_opal();
	test_myki();
	test_suica();
	test_icoca();
	test_unknown();
	test_stations(table);           /* (last: with a table loaded the other tests would see names, not codes) */
	printf("%d checks, %d failed\n", checks, failed);
	return failed != 0;
}
