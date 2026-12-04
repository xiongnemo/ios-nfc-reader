#!/usr/bin/env python3
"""mdst2tab.py RAIL.mdst BUS.mdst OUT.bin [--dump]: Metrodroid's Suica station tables (MdST, GPL-3.0-or-later -- see
data/DATA-NOTICE.md) into the one table NFC Reader looks stations up in (lib/stations.c).

MdST: "MdST", the schema version and the index's offset (both big-endian 32-bit), a varint-prefixed StationDb header,
then varint-prefixed Station messages (protobuf: 1 id, 8 Names {1 english, 2 local, 3 english_short, 4 local_short},
4/5 latitude/longitude, 6 operator, 7 lines), then the index. Only the ids and the names are kept.

OUT (little-endian): "NFST", version 1, the count; per station, sorted by key: the key (u32: kind << 24 | id; kind
1 = rail, 2 = bus), the offsets of its local and English names (u32 each) in the string pool after the entries
(UTF-8, each ending in a 0). --dump prints the stations instead (key, local, English) for checks."""
import struct
import sys

KIND_RAIL, KIND_BUS = 1, 2


def varint(data, at):
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 0x7f) << shift
        if byte < 0x80:
            return value, at
        shift += 7


def fields(data):
    """(field number, wire type, value) of a protobuf message: varints as ints, length-delimited as bytes"""
    at = 0
    while at < len(data):
        key, at = varint(data, at)
        number, wire = key >> 3, key & 7
        if wire == 0:
            value, at = varint(data, at)
        elif wire == 1:
            value, at = data[at:at + 8], at + 8
        elif wire == 2:
            length, at = varint(data, at)
            value, at = data[at:at + length], at + length
        elif wire == 5:
            value, at = data[at:at + 4], at + 4
        else:
            raise ValueError('wire type %d' % wire)
        yield number, wire, value


def names(data):
    out = {}
    for number, wire, value in fields(data):
        if wire == 2 and number in (1, 2, 3, 4):
            out[number] = value.decode('utf-8')
    return out.get(2) or out.get(4) or '', out.get(1) or out.get(3) or ''


def stations(path):
    data = open(path, 'rb').read()
    if data[:4] != b'MdST':
        raise ValueError('%s: not an MdST file' % path)
    version, index_offset = struct.unpack('>II', data[4:12])
    header_length, at = varint(data, 12)
    notice = ''
    for number, wire, value in fields(data[at:at + header_length]):
        if number == 6 and wire == 2:
            notice = value.decode('utf-8')
    at += header_length
    start = at
    out = []
    while at < start + index_offset:
        length, at = varint(data, at)
        sid, local, english = None, '', ''
        for number, wire, value in fields(data[at:at + length]):
            if number == 1 and wire == 0:
                sid = value
            elif number == 8 and wire == 2:
                local, english = names(value)
        at += length
        if sid is not None and (local or english):
            out.append((sid, local, english))
    return version, notice, out


def main():
    args = [a for a in sys.argv[1:] if a != '--dump']
    if len(args) != 3:
        sys.exit(__doc__)
    table = []
    for kind, path in ((KIND_RAIL, args[0]), (KIND_BUS, args[1])):
        version, notice, rows = stations(path)
        print('mdst2tab: %s: schema %d, %d stations%s' % (path, version, len(rows),
              ' (notice: %s)' % notice if notice else ''), file=sys.stderr)
        for sid, local, english in rows:
            if sid > 0xffffff:
                raise ValueError('%s: id %#x does not fit 24 bits' % (path, sid))
            table.append((kind << 24 | sid, local, english))
    table.sort()
    # A key more than once (12-05: rail 33 times, bus 592). Rail: spellings of one station (御免 / 後免, 日本大通 /
    # 日本大通り) -> the first kept. Bus: a card's bus record has the line's and the stop's low bytes only, so one key
    # is stops of different operators -> kept only if every entry names the same stop (a wrong name is worse than
    # the code the app shows instead).
    by_key = {}
    for key, local, english in table:
        by_key.setdefault(key, []).append((local, english))
    unique, ambiguous = [], 0
    for key in sorted(by_key):
        rows = by_key[key]
        if key >> 24 == KIND_BUS and len({local for local, _ in rows}) > 1:
            ambiguous += 1
            continue
        unique.append((key, rows[0][0], rows[0][1]))
    print('mdst2tab: %d keys more than once; %d ambiguous bus stops left out' %
          (sum(1 for r in by_key.values() if len(r) > 1), ambiguous), file=sys.stderr)
    table = unique
    if '--dump' in sys.argv:
        for key, local, english in table:
            print('%08x\t%s\t%s' % (key, local, english))
        return
    pool, offsets, entries = bytearray(), {}, bytearray()

    def text(s):
        if s not in offsets:
            offsets[s] = len(pool)
            pool.extend(s.encode('utf-8') + b'\0')
        return offsets[s]
    for key, local, english in table:
        entries += struct.pack('<III', key, text(local), text(english))
    with open(args[2], 'wb') as f:
        f.write(b'NFST' + struct.pack('<II', 1, len(table)) + entries + pool)
    print('mdst2tab: %s: %d stations, %d bytes' % (args[2], len(table), 12 + len(entries) + len(pool)), file=sys.stderr)


main()
