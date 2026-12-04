/*
 * felica.h -- FeliCa (NFC-F) commands that need no key, for the modules of FeliCa cards: Japan's transit IC family
 * now (Suica, ICOCA, PASMO, ...); Octopus, nanaco, WAON, Edy later. Service codes go little-endian on the air, system
 * codes big-endian. Only services whose attribute allows reading without encryption are read.
 */
#ifndef NFCREADER_FELICA_H
#define NFCREADER_FELICA_H

#include "card.h"

#define FELICA_BLOCK 16
#define FELICA_SERVICES_MAX 32          /* per Request Service */

/* Request System Code: the systems on the card into codes; how many, or -1 */
int felica_system_codes(const struct nfc_target *target, uint16_t *codes, int capacity);

/* Request Service: each code's key version into versions (0xFFFF: the card has no such service); 0, or -1 */
int felica_request_service(const struct nfc_target *target, const uint16_t *codes, int count, uint16_t *versions);

/* Read Without Encryption, one block of one service; 0, 1 if the card has no such block (status flags set), -1 */
int felica_read(const struct nfc_target *target, uint16_t service, uint8_t block, uint8_t out[FELICA_BLOCK]);

#endif
