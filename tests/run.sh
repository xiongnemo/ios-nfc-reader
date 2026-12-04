#!/bin/bash
# The card library (lib/) against the simulated cards of tests/nfcreader_test.c, with the station table made from
# data/*.mdst; on Linux (gcc) and macOS (clang) alike. -v: each card as the app lists it, and the commands sent.
# The library is built as plain C11 with -pedantic (it goes into the iOS app as is); the test file may use GNU C.
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
CC=${HOST_CC:-cc}
O=$(mktemp -d)
trap 'rm -rf "$O"' EXIT
SAN="-fsanitize=address,undefined"
for c in "$HERE"/lib/*.c; do
	$CC -std=c11 -pedantic -O1 -g -Wall -Wextra -Werror $SAN -I"$HERE/lib" -c -o "$O/$(basename "$c" .c).o" "$c"
done
$CC -std=gnu11 -O1 -g -Wall -Wextra -Werror $SAN -I"$HERE/lib" -o "$O/nfcreader_test" "$HERE/tests/nfcreader_test.c" "$O"/*.o
python3 -I "$HERE/tools/mdst2tab.py" "$HERE/data/suica_rail.mdst" "$HERE/data/suica_bus.mdst" "$O/stations-jp.bin" 2>/dev/null
"$O/nfcreader_test" "$O/stations-jp.bin" "$@"
