/*
 * apdu.h -- ISO 7816-4 commands over an ISO-DEP target (card.h), with what cards answer that a reader must follow up:
 * 61 xx (GET RESPONSE for the rest) and 6C xx (the same command again with Le xx).
 */
#ifndef NFCREADER_APDU_H
#define NFCREADER_APDU_H

#include "card.h"

#define APDU_ANSWER_MAX 512

struct apdu_answer {
	uint8_t data[APDU_ANSWER_MAX];
	size_t length;                  /* without SW1 SW2 */
	uint16_t sw;                    /* 0x9000: done */
};

/* One command (CLA INS P1 P2 [Lc data] [Le]); 0 if the card answered at all (look at sw), -1 if not */
int apdu(const struct nfc_target *target, const uint8_t *command, size_t length, struct apdu_answer *answer);

/* SELECT by name (an AID or "2PAY.SYS.DDF01") */
int apdu_select(const struct nfc_target *target, const uint8_t *name, size_t length, struct apdu_answer *answer);

/* READ RECORD record of short file sfi */
int apdu_read_record(const struct nfc_target *target, uint8_t sfi, uint8_t record, struct apdu_answer *answer);

/* hex of bytes into out ("A0000000031010") */
void hex_string(const uint8_t *bytes, size_t length, char *out, size_t size);

#endif
