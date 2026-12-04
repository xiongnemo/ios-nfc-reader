/*
 * pboc.h -- what China's transit cards share: the PBOC electronic purse (JR/T 0025, the "EP"). T-Union and the city
 * cards (Beijing, Shanghai, Shenzhen Tong, Lingnan Pass, ...) differ in how their application is selected and in
 * their own files, but most keep the purse the same way: GET BALANCE, and the last transactions as 23-byte records
 * in short file 0x18. A city card module is then: select its application, read its own info file, call these.
 */
#ifndef NFCREADER_PBOC_H
#define NFCREADER_PBOC_H

#include "apdu.h"

#define PBOC_SFI_PUBLIC 0x15            /* public application data (JT/T 978: issuer, number, dates) */
#define PBOC_SFI_RECORDS 0x18           /* the purse's transaction records */
#define PBOC_SFI_TRIPS 0x1e             /* JT/T 978 transit records (line, station; per-city meaning: later) */

/* READ BINARY of a whole short file */
int pboc_read_binary(const struct nfc_target *target, uint8_t sfi, struct apdu_answer *answer);

/* the purse's balance in fen into *balance; 0, or -1 if the card would not say */
int pboc_balance(const struct nfc_target *target, int64_t *balance);

/* the purse's records (newest first) appended to info->record; how many */
int pboc_records(const struct nfc_target *target, uint8_t sfi, struct card_info *info);

/* "20261204" from 4 BCD bytes, "" if they are not a date */
void pboc_date(const uint8_t *bcd, char *out, size_t size);

#endif
