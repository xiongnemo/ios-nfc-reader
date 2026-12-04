/*
 * card.h -- NFC Reader's model (2026-12-04): what any card reader module finds on a card, and the modules
 * themselves. The app shows a struct card_info whatever the card was; a new kind of card is a new module in
 * readers.c, nothing else.
 *
 * Read only, always: no module writes to a card, asks for a PIN or a cryptogram, or keeps a key. Fields marked
 * sensitive (a card number) are shown masked until the user asks.
 *
 * NFC Reader is the read-only card reader of the iOS port on the Redmi K40 (its NFC chip: an NXP SN100U, driven by
 * the kernel's own NCI driver, bsd/dev/hakios.nfc.c -- not Apple's nfcd). Plain C; tested on a computer (tests/).
 */
#ifndef NFCREADER_CARD_H
#define NFCREADER_CARD_H

#include <stddef.h>
#include <stdint.h>

/* RF technologies (bit mask): what a module can talk to, what the kernel found the card speaking */
enum nfc_tech {
	NFC_TECH_ISO_DEP_A = 1 << 0,    /* ISO 14443-4 over type A: bank cards, most transit cards */
	NFC_TECH_ISO_DEP_B = 1 << 1,    /* ISO 14443-4 over type B: some transit / ID cards */
	NFC_TECH_FELICA    = 1 << 2,    /* NFC-F: Octopus, Suica (a module and the kernel's NFC-F polling: later) */
	NFC_TECH_ISO15693  = 1 << 3,    /* NFC-V: library / ski tags (later) */
	NFC_TECH_T2T       = 1 << 4,    /* NFC Forum type 2 (NTAG, Ultralight): NDEF tags (later) */
};
#define NFC_TECH_ISO_DEP (NFC_TECH_ISO_DEP_A | NFC_TECH_ISO_DEP_B)

/* The card in the field, as the transport sees it */
struct nfc_target {
	unsigned tech;                  /* one of enum nfc_tech */
	uint8_t uid[10];
	size_t uid_length;
	/*
	 * One command to the card, its answer back; 0 on success, nonzero if the card left the field or the transport
	 * failed. ISO-DEP: an APDU, the answer with SW1 SW2 (DESFire native commands go wrapped, CLA 0x90). FeliCa: a
	 * command from its code on (code, IDm, ...), the answer from its response code on -- the transport adds and
	 * strips the length byte (and the CRC); uid is the IDm the card answered polling (system code 0xFFFF) with.
	 * T2T / ISO 15693: their own frames (later).
	 */
	int (*transceive)(void *ctx, const uint8_t *command, size_t command_length, uint8_t *answer, size_t capacity,
	    size_t *answer_length);
	void *ctx;
};

/* The reader's side that some cards ask for (an EMV PDOL's date, unpredictable number, country, currency) */
struct nfc_terminal {
	uint8_t date[3];                /* YYMMDD, BCD */
	uint8_t unpredictable[4];
	uint16_t country;               /* ISO 3166 numeric as BCD (0x0156 China); 0: 0x0840, which says nothing of us */
	uint16_t currency;              /* ISO 4217 numeric as BCD (0x0156 CNY); 0: 0x0840 */
};

enum card_kind { CARD_UNKNOWN = 0, CARD_BANK, CARD_TRANSIT, CARD_TAG };

#define CARD_FIELDS_MAX 16
#define CARD_RECORDS_MAX 30

struct card_field {
	char label[24];                 /* "Card number", "Expires", "Cardholder", "Application" */
	char value[48];
	int sensitive;                  /* shown masked until asked (the card number) */
};

/* One transaction from the card's own log: a purchase, a top-up, a ride */
struct card_record {
	char date[11];                  /* "2026-12-04" or "" */
	char time[9];                   /* "13:05:59" or "" */
	int64_t amount;                 /* minor units (cents, fen, yen); negative: money out of a purse */
	int amount_unknown;             /* 1: the card does not say (Opal's last tap, Japan IC's oldest record) */
	uint16_t currency;              /* ISO 4217 numeric (840, 156, ...); 0: not given */
	int has_balance_after;
	int64_t balance_after;          /* the purse after this one (Japan IC keeps it per record) */
	char what[24];                  /* "purchase", "top-up", "refund", ... */
	char place[96];                 /* merchant name, terminal id, stations -- if the card gives one (UTF-8) */
};

struct card_info {
	enum card_kind kind;
	char reader[16];                /* which module read it: "emv", "t-union", ... */
	char issuer[32];                /* "Visa", "UnionPay", "T-Union (China transit)" */
	char title[48];                 /* what the app shows big: the card's label, or the issuer */
	int field_count;
	struct card_field field[CARD_FIELDS_MAX];
	int has_balance;
	int64_t balance;                /* minor units */
	uint16_t balance_currency;
	int record_count;
	struct card_record record[CARD_RECORDS_MAX];
	char error[96];                 /* why a module stopped, "" if it did not */
};

/* A module: which technologies it speaks, and its probe -- 1 the card is its kind and was read into info, 0 not its
 * kind (try the next module), -1 its kind but reading failed (info->error says why) */
struct card_reader {
	const char *name;
	unsigned techs;
	int (*probe)(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info);
};

/* Every module in the order they are tried (readers.c) */
extern const struct card_reader *const card_readers[];

/* The card in the field read by the first module that knows it: 1 read, 0 no module knows it, -1 failed */
int card_read(const struct nfc_target *target, const struct nfc_terminal *terminal, struct card_info *info);

/* Helpers for modules */
void card_field(struct card_info *info, const char *label, const char *value, int sensitive);
const char *card_field_value(const struct card_info *info, const char *label);
void card_mask_number(const char *digits, char *out, size_t size);       /* "•••• •••• •••• 1111" */
const char *card_currency(uint16_t numeric);                            /* 156 -> "CNY"; "" if unknown or 0 */
int card_currency_digits(uint16_t numeric);                             /* minor-unit digits: 2, JPY / KRW 0 */
void card_date(int64_t days_since_1970, char *out, size_t size);        /* "2026-12-04" */
void card_utf8_fit(char *text);         /* a UTF-8 sequence cut short at the end (snprintf's truncation) taken off */

#endif
