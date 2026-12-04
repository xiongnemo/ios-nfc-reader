/*
 * emv.h -- the bank card module (reader_emv.c): a contactless EMV card read the way a terminal begins a
 * transaction, without one -- PPSE (or the known AIDs), SELECT, GET PROCESSING OPTIONS with a zero amount, READ
 * RECORD, the card's own transaction log (9F4D / 9F4F). Out come the number, expiry, the name if the card gives it,
 * the application and the log. No PIN or CVV is asked for; the cryptogram a card may put into its GPO answer (any
 * reader's GPO makes one, and moves the card's counter) is never kept or shown.
 */
#ifndef NFCREADER_EMV_H
#define NFCREADER_EMV_H

#include "card.h"

extern const struct card_reader card_reader_emv;

#endif
