#!/bin/bash
# NFCReader.ipa, not signed by Apple: for an iOS that installs apps without Apple's signature (the Redmi K40 / POCO F3
# port, github.com/xiongnemo/hakios-alioth: its kernel has the NFC reader the app talks to, /dev/hakios-nfc).
#   macOS:      ./build.sh                      (Xcode's clang and iPhoneOS SDK, through xcrun)
#   elsewhere:  CC=<a clang that targets iOS and links with ld64> SDK=<an iPhoneOS SDK> ./build.sh
#               e.g. CC=xnu-clang SDK=$THEOS/sdks/iPhoneOS16.5.sdk
# OUT=DIR (default build/): DIR/Payload/NFCReader.app and DIR/NFCReader.ipa.
# With ldid on PATH (or LDID=another one) the program gets an ad-hoc signature from it (it needs no entitlement).
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$HERE/build}
if [ -z "${SDK:-}" ] && command -v xcrun >/dev/null 2>&1; then
	SDK=$(xcrun --sdk iphoneos --show-sdk-path)
	CC=${CC:-$(xcrun --sdk iphoneos --find clang)}
fi
: "${SDK:?SDK: an iPhoneOS SDK (on macOS xcrun finds it)}"
CC=${CC:-clang}
LDID=${LDID:-ldid}
APP=$OUT/Payload/NFCReader.app

rm -rf "$OUT/Payload" "$OUT/NFCReader.ipa"
mkdir -p "$APP"
# (-target, not -arch and -miphoneos-version-min: a wrapper such as xnu-clang puts its own -target ios16.5 first, which
# wins over -miphoneos-version-min; the last -target is the one that counts)
$CC -target arm64-apple-ios15.0 -isysroot "$SDK" -O2 -fobjc-arc -Wall -Wno-unused-parameter -I"$HERE/lib" \
	-framework UIKit -framework Foundation -framework CoreGraphics \
	-o "$APP/NFCReader" "$HERE"/app/*.m "$HERE"/lib/*.c
if command -v "$LDID" >/dev/null 2>&1; then
	"$LDID" -S "$APP/NFCReader"
	echo "build.sh: signed (ad hoc) by $LDID"
fi
sed 's/\r$//' "$HERE/Info.plist" > "$APP/Info.plist"
# the station names of Japan's IC cards, from Metrodroid's tables (data/DATA-NOTICE.md)
python3 -I "$HERE/tools/mdst2tab.py" "$HERE/data/suica_rail.mdst" "$HERE/data/suica_bus.mdst" "$APP/stations-jp.bin"
cp "$HERE/data/DATA-NOTICE.md" "$APP/"
for lang in en zh-Hans; do
	mkdir -p "$APP/$lang.lproj"
	cp "$HERE/strings/$lang.strings" "$APP/$lang.lproj/Localizable.strings"
done
python3 -I "$HERE/mkicon.py" "$APP"
printf 'APPL????' > "$APP/PkgInfo"
(cd "$OUT" && python3 -c "import shutil; shutil.make_archive('NFCReader', 'zip', '.', 'Payload')" && mv NFCReader.zip NFCReader.ipa)
ls -l "$OUT/NFCReader.ipa"
