/* stations.c -- station names by code (stations.h). The file: "NFST", version, count; count entries of (key,
 * local name's offset, English name's offset), sorted by key; then the names (UTF-8, each ending in a 0). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "stations.h"

#define KIND_RAIL 1u
#define KIND_BUS 2u

static uint8_t *table;
static size_t table_length, count;
static int english;

static uint32_t
le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int
stations_load_bytes(const void *bytes, size_t length)
{
	const uint8_t *b = bytes;
	size_t n;

	if (length < 12 || memcmp(b, "NFST", 4) != 0 || le32(b + 4) != 1) {
		return -1;
	}
	n = le32(b + 8);
	if (n > (length - 12) / 12) {
		return -1;
	}
	free(table);
	table = malloc(length + 1);
	if (table == NULL) {
		count = 0;
		return -1;
	}
	memcpy(table, b, length);
	table[length] = 0;              /* (a last name without its 0 still ends) */
	table_length = length;
	count = n;
	return 0;
}

int
stations_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	uint8_t *bytes;
	long length;
	int r = -1;

	if (f == NULL) {
		return -1;
	}
	if (fseek(f, 0, SEEK_END) == 0 && (length = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
	    (bytes = malloc((size_t)length)) != NULL) {
		if (fread(bytes, 1, (size_t)length, f) == (size_t)length) {
			r = stations_load_bytes(bytes, (size_t)length);
		}
		free(bytes);
	}
	fclose(f);
	return r;
}

size_t
stations_count(void)
{
	return count;
}

void
stations_prefer_english(int yes)
{
	english = yes != 0;
}

static const char *
lookup(uint32_t key)
{
	size_t lo = 0, hi = count, pool = 12 + 12 * count;

	while (lo < hi) {
		size_t mid = lo + (hi - lo) / 2;
		const uint8_t *e = table + 12 + 12 * mid;
		uint32_t k = le32(e);

		if (k == key) {
			uint32_t local = le32(e + 4), en = le32(e + 8), at = english ? en : local;

			if (pool + at >= table_length || table[pool + at] == 0) {
				at = english ? local : en;          /* (one of the two may be empty) */
			}
			return pool + at < table_length && table[pool + at] != 0 ? (const char *)table + pool + at : NULL;
		}
		if (k < key) {
			lo = mid + 1;
		} else {
			hi = mid;
		}
	}
	return NULL;
}

const char *
stations_rail(unsigned region, unsigned line, unsigned station)
{
	uint32_t id = ((region >> 6) & 0xff) << 16 | (line & 0xff) << 8 | (station & 0xff);

	return table == NULL || id == 0 ? NULL : lookup(KIND_RAIL << 24 | id);
}

const char *
stations_bus(unsigned line, unsigned stop)
{
	uint32_t id = (line & 0xff) << 8 | (stop & 0xff);

	return table == NULL || id == 0 ? NULL : lookup(KIND_BUS << 24 | id);
}
