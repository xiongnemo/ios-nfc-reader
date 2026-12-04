/* card.c -- the module loop and the helpers modules share (card.h). */
#include <stdio.h>
#include <string.h>

#include "card.h"

int
card_read(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info)
{
	for (int i = 0; card_readers[i] != NULL; i++) {
		const struct card_reader *r = card_readers[i];
		int got;

		if ((r->techs & target->tech) == 0) {
			continue;
		}
		memset(info, 0, sizeof(*info));
		got = r->probe(target, terminal, info);
		if (got != 0) {
			if (info->reader[0] == 0) {
				snprintf(info->reader, sizeof(info->reader), "%s", r->name);
			}
			return got;
		}
	}
	memset(info, 0, sizeof(*info));
	snprintf(info->error, sizeof(info->error), "no module knows this card");
	return 0;
}

void
card_field(struct card_info *info, const char *label, const char *value, int sensitive)
{
	struct card_field *f;

	if (info->field_count >= CARD_FIELDS_MAX) {
		return;
	}
	f = &info->field[info->field_count++];
	snprintf(f->label, sizeof(f->label), "%s", label);
	snprintf(f->value, sizeof(f->value), "%s", value);
	f->sensitive = sensitive;
}

const char *
card_field_value(const struct card_info *info, const char *label)
{
	for (int i = 0; i < info->field_count; i++) {
		if (strcmp(info->field[i].label, label) == 0) {
			return info->field[i].value;
		}
	}
	return NULL;
}

const char *
card_currency(uint16_t numeric)
{
	static const struct {
		uint16_t numeric;
		char code[4];
	} codes[] = {
		{ 156, "CNY" }, { 344, "HKD" }, { 446, "MOP" }, { 901, "TWD" }, { 392, "JPY" }, { 410, "KRW" },
		{ 702, "SGD" }, { 840, "USD" }, { 978, "EUR" }, { 826, "GBP" }, { 124, "CAD" }, { 36, "AUD" },
	};

	for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
		if (codes[i].numeric == numeric) {
			return codes[i].code;
		}
	}
	return "";
}

int
card_currency_digits(uint16_t numeric)
{
	return numeric == 392 || numeric == 410 ? 0 : 2;
}

void
card_utf8_fit(char *text)
{
	size_t n = strlen(text), lead = n;
	unsigned continuation = 0;

	while (lead > 0 && continuation < 4 && ((unsigned char)text[lead - 1] & 0xc0) == 0x80) {
		lead--, continuation++;
	}
	if (lead == 0 || ((unsigned char)text[lead - 1] & 0x80) == 0) {
		if (continuation != 0) {
			text[lead] = 0;         /* (continuation bytes with no lead byte) */
		}
		return;
	}
	unsigned char c = (unsigned char)text[lead - 1];
	unsigned want = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;

	if (want != continuation) {
		text[lead - 1] = 0;             /* (the last character incomplete: it goes) */
	}
}

/* the proleptic Gregorian date of a day count (H. Hinnant's civil_from_days) */
void
card_date(int64_t days, char *out, size_t size)
{
	int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
	int64_t doe = z - era * 146097;
	int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	int64_t mp = (5 * doy + 2) / 153;
	int64_t d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
	int64_t y = yoe + era * 400 + (m <= 2);

	snprintf(out, size, "%04lld-%02lld-%02lld", (long long)y, (long long)m, (long long)d);
}

/* all but the last four digits as dots, in groups of four from the left: "•••• •••• •••• 1111" */
void
card_mask_number(const char *digits, char *out, size_t size)
{
	static const char dot[] = "\xe2\x80\xa2";       /* U+2022 */
	size_t count = strlen(digits), n = 0;

	if (size == 0) {
		return;
	}
	for (size_t i = 0; i < count; i++) {
		const char *put = i + 4 < count ? dot : (const char[2]){ digits[i], 0 };
		size_t len = strlen(put) + (i > 0 && i % 4 == 0);

		if (n + len + 1 > size) {
			break;
		}
		if (i > 0 && i % 4 == 0) {
			out[n++] = ' ';
		}
		memcpy(out + n, put, strlen(put));
		n += strlen(put);
	}
	out[n] = 0;
}
