/*
 * nfcread -- the card library (../src) on the phone's NFC chip (/dev/hakios-nfc, kernel boot-arg nfc=2), for tests
 * from a shell before the app exists. Waits for a card, reads it with the first module that knows it, prints what it
 * found; the card number masked unless -s.
 *
 *   nfcread [-s] [-n] [SECONDS]     -n: only the card's identity (no module run); SECONDS: how long to wait (20)
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "apdu.h"
#include "card.h"
#include "hakios.nfc.h"

static int fd = -1;
static unsigned exchanges;
static int verbose;

static int
xfer(void *ctx, const uint8_t *command, size_t length, uint8_t *answer, size_t capacity, size_t *got)
{
	static struct hakios_nfc_xfer x;

	(void)ctx;
	if (length > sizeof(x.command)) {
		return -1;
	}
	memset(&x, 0, sizeof(x));
	x.timeout_ms = 2000;
	x.command_length = (uint32_t)length;
	memcpy(x.command, command, length);
	if (ioctl(fd, HAKIOS_NFC_XFER, &x) != 0) {
		fprintf(stderr, "nfcread: exchange %u: %s (status %#x)\n", exchanges + 1, strerror(errno), x.status);
		return -1;
	}
	exchanges++;
	if (verbose) {
		char h[1100];

		hex_string(command, length, h, sizeof(h));
		printf("  > %s\n", h);
		hex_string(x.answer, x.answer_length, h, sizeof(h));
		printf("  < %s\n", h);
	}
	if (x.answer_length > capacity) {
		return -1;
	}
	memcpy(answer, x.answer, x.answer_length);
	*got = x.answer_length;
	return 0;
}

static void
print_card(const struct card_info *info, int show)
{
	static const char *kinds[] = { "unknown", "bank", "transit", "tag" };

	printf("%s card, read by \"%s\"\n  %s (%s)\n", kinds[info->kind], info->reader, info->title, info->issuer);
	for (int i = 0; i < info->field_count; i++) {
		char masked[80];

		if (info->field[i].sensitive && !show) {
			card_mask_number(info->field[i].value, masked, sizeof(masked));
		}
		printf("  %-12s %s\n", info->field[i].label, info->field[i].sensitive && !show ? masked : info->field[i].value);
	}
	if (info->has_balance) {
		int digits = card_currency_digits(info->balance_currency);

		printf("  %-12s %s %.*f\n", "Balance", card_currency(info->balance_currency), digits,
		    (double)info->balance / (digits ? 100 : 1));
	}
	for (int i = 0; i < info->record_count; i++) {
		const struct card_record *r = &info->record[i];
		int digits = card_currency_digits(r->currency);
		char amount[24] = "?";

		if (!r->amount_unknown) {
			snprintf(amount, sizeof(amount), "%+.*f", digits, (double)r->amount / (digits ? 100 : 1));
		}
		printf("  %s %-8s %10s %s  %-22s %s\n", r->date, r->time, amount, card_currency(r->currency), r->what,
		    r->place);
	}
	if (info->error[0]) {
		printf("  (stopped: %s)\n", info->error);
	}
}

int
main(int argc, char **argv)
{
	int show = 0, identity_only = 0, seconds = 20;
	const char *raw[8];
	int raw_count = 0;
	struct hakios_nfc_wait w;
	struct nfc_target target;
	struct nfc_terminal terminal;
	struct card_info info;
	char hex[160];
	time_t now = time(NULL);
	struct tm tm;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-s") == 0) {
			show = 1;
		} else if (strcmp(argv[i], "-x") == 0 && i + 1 < argc && raw_count < 8) {
			raw[raw_count++] = argv[++i];
			identity_only = 1;
		} else if (strcmp(argv[i], "-v") == 0) {
			verbose = 1;
		} else if (strcmp(argv[i], "-n") == 0) {
			identity_only = 1;
		} else {
			seconds = atoi(argv[i]);
		}
	}
	fd = open("/dev/hakios-nfc", O_RDWR);
	if (fd < 0) {
		fprintf(stderr, "nfcread: /dev/hakios-nfc: %s (the kernel's boot-arg nfc=2?)\n", strerror(errno));
		return 1;
	}
	memset(&w, 0, sizeof(w));
	w.timeout_ms = (uint32_t)(seconds > 0 && seconds <= 60 ? seconds : 20) * 1000;
	printf("nfcread: waiting %u s for a card ...\n", w.timeout_ms / 1000);
	fflush(stdout);
	if (ioctl(fd, HAKIOS_NFC_WAIT, &w) != 0) {
		fprintf(stderr, "nfcread: no card: %s\n", strerror(errno));
		close(fd);
		return 2;
	}
	hex_string(w.card.id, w.card.id_length, hex, sizeof(hex));
	printf("card: %s, protocol %#x, interface %#x, id %s", w.card.tech == HAKIOS_NFC_ISO_DEP_A ? "NFC-A" :
	    w.card.tech == HAKIOS_NFC_ISO_DEP_B ? "NFC-B" : "NFC-F", w.card.protocol, w.card.interface, hex);
	if (w.card.tech == HAKIOS_NFC_ISO_DEP_A) {
		printf(", ATQA %04x SAK %02x", w.card.sens_res, w.card.sel_res);
	}
	hex_string(w.card.params, w.card.params_length, hex, sizeof(hex));
	printf(", %s %s\n", w.card.tech == HAKIOS_NFC_FELICA ? "SENSF_RES" : "ATS/ATTRIB", hex);
	if (!identity_only) {
		memset(&target, 0, sizeof(target));
		target.tech = w.card.tech;
		target.uid_length = w.card.id_length <= sizeof(target.uid) ? w.card.id_length : sizeof(target.uid);
		memcpy(target.uid, w.card.id, target.uid_length);
		target.transceive = xfer;
		memset(&terminal, 0, sizeof(terminal));
		localtime_r(&now, &tm);
		terminal.date[0] = (uint8_t)(((tm.tm_year % 100) / 10) << 4 | (tm.tm_year % 10));
		terminal.date[1] = (uint8_t)(((tm.tm_mon + 1) / 10) << 4 | ((tm.tm_mon + 1) % 10));
		terminal.date[2] = (uint8_t)((tm.tm_mday / 10) << 4 | (tm.tm_mday % 10));
		arc4random_buf(terminal.unpredictable, sizeof(terminal.unpredictable));
		int got = card_read(&target, &terminal, &info);

		printf("card_read: %d (%u exchanges)\n", got, exchanges);
		if (got != 0) {
			print_card(&info, show);
		} else {
			printf("  %s\n", info.error);
		}
	}
	for (int r = 0; r < raw_count; r++) {          /* -x HEX: raw commands (tests) */
		uint8_t c[256], ans[600];
		size_t n = 0, got = 0;

		for (const char *h = raw[r]; h[0] && h[1] && n < sizeof(c); h += 2) {
			unsigned v;

			sscanf(h, "%2x", &v);
			c[n++] = (uint8_t)v;
		}
		verbose = 1;
		if (xfer(NULL, c, n, ans, sizeof(ans), &got) != 0) {
			printf("  (no answer)\n");
		}
	}
	ioctl(fd, HAKIOS_NFC_RELEASE);
	close(fd);
	return 0;
}
