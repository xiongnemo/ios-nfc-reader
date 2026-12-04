/*
 * transit.h -- the transit card modules. Each is its own reader_*.c with one struct card_reader, listed in readers.c.
 *
 * Now:
 *   T-Union (交通联合, China's nationwide card: AID A000000632010105, a PBOC purse -- pboc.h): balance, 10 records
 *   Opal (Transport for NSW: DESFire, desfire.h): balance, the last tap
 *   Myki (Public Transport Victoria: DESFire): the card number only -- the rest is behind keys
 *   Japan IC (Suica, ICOCA, PASMO, Kitaca, TOICA, manaca, SUGOCA, nimoca, Hayakaken, PiTaPa: FeliCa, felica.h):
 *     balance, 20 records with their stations' names (stations.h)
 * Later: city cards that are not (or not only) T-Union -- Beijing, Shanghai, Shenzhen Tong, Lingnan Pass (ISO-DEP,
 *   pboc.h for the purse); Octopus (FeliCa); more DESFire cities (Clipper, ORCA, Leap, ...); MIFARE Classic cities
 *   (keys needed: not planned).
 *
 * Opal's, Myki's and the Japan IC cards' layouts as documented by the Metrodroid project (metrodroid.org); the code
 * here is our own.
 */
#ifndef NFCREADER_TRANSIT_H
#define NFCREADER_TRANSIT_H

#include "card.h"

extern const struct card_reader card_reader_tunion;
extern const struct card_reader card_reader_opal;
extern const struct card_reader card_reader_myki;
extern const struct card_reader card_reader_japan_ic;

#endif
