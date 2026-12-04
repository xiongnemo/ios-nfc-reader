/*
 * stations.h -- the names of Japan's IC-card station codes (stations-jp.bin, made by tools/mdst2tab.py from
 * Metrodroid's Suica tables: GPL-3.0-or-later, see data/DATA-NOTICE.md). Without a loaded table every lookup says
 * NULL and the Japan IC module shows the codes.
 */
#ifndef NFCREADER_STATIONS_H
#define NFCREADER_STATIONS_H

#include <stddef.h>
#include <stdint.h>

/* the table in memory (the file read whole); 0, or -1 if it is not one */
int stations_load(const char *path);
int stations_load_bytes(const void *bytes, size_t length);     /* (a copy is kept) */
size_t stations_count(void);

/* names in English rather than the local ones (Japanese): the app's choice by the user's language */
void stations_prefer_english(int english);

/* a rail station: the record's region byte, line and station codes (Metrodroid's SuicaDBUtil: area = region >> 6) */
const char *stations_rail(unsigned region, unsigned line, unsigned station);

/* a bus stop: the record's line and stop codes (their low bytes: only stops no other operator shares them with) */
const char *stations_bus(unsigned line, unsigned stop);

#endif
