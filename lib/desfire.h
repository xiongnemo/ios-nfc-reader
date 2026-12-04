/*
 * desfire.h -- MIFARE DESFire native commands, ISO-wrapped (CLA 0x90, SW 91 xx), for the modules of cards built on
 * it: Opal, Myki now; Clipper, ORCA, Leap, Adelaide Metrocard, ... later. Only what reads without a key: selecting an
 * application, reading a file whose access rights let anyone read it ("free" read). A file that wants a key is
 * reported as locked (91 9D / 91 AE), never attacked.
 */
#ifndef NFCREADER_DESFIRE_H
#define NFCREADER_DESFIRE_H

#include "apdu.h"

#define DESFIRE_OK 0x9100
#define DESFIRE_MORE 0x91af
#define DESFIRE_DENIED 0x919d           /* the file's access rights want authentication */
#define DESFIRE_AUTH_ERROR 0x91ae
#define DESFIRE_NO_APP 0x91a0
#define DESFIRE_NO_FILE 0x91f0

/* one native command; frames that end 91 AF are followed (90 AF) and appended. 0 if the card answered (see sw) */
int desfire_command(const struct nfc_target *target, uint8_t command, const uint8_t *data, size_t length,
    struct apdu_answer *answer);

/* SELECT APPLICATION aid (24 bits); 0 if selected, -1 if the card has no such application (or is no DESFire) */
int desfire_select(const struct nfc_target *target, uint32_t aid);

/* READ DATA of a standard / backup file (length 0: the whole file); 0, or the 91 xx status the card refused with */
int desfire_read(const struct nfc_target *target, uint8_t file, uint32_t offset, uint32_t length,
    struct apdu_answer *answer);

#endif
