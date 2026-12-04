/*
 * readers.c -- every card module, in the order card_read() tries them (card.h). A module is tried only if it speaks
 * the technology the card answered with; the first that says "mine" (1, or -1 for "mine, but it failed") wins.
 *
 * Adding a card kind: write reader_<name>.c with a const struct card_reader, declare it in its family's header
 * (transit.h, emv.h, tags.h later), and put it here. Specific cards before generic ones: a city card that also
 * carries T-Union before T-Union; transit before bank cards (some transit cards answer a PPSE too).
 */
#include <stddef.h>

#include "emv.h"
#include "transit.h"

const struct card_reader *const card_readers[] = {
	/* ISO-DEP: transit */
	/* &card_reader_beijing, &card_reader_shenzhen, &card_reader_lingnan, ... (later: city cards, pboc.h) */
	&card_reader_tunion,
	/* ISO-DEP, DESFire: transit (&card_reader_clipper, &card_reader_orca, ... later) */
	&card_reader_opal,
	&card_reader_myki,
	/* ISO-DEP: bank cards */
	&card_reader_emv,
	/* NFC-F (the kernel's FeliCa polling: with the NFC driver) */
	&card_reader_japan_ic,
	/* &card_reader_octopus (later) */
	/* NFC-A type 2 / NFC-V: &card_reader_ndef (later: NDEF tags, read only) */
	NULL,
};
