# NFC Reader

[中文](README.zh.md)

A read-only NFC card reader for the [Redmi K40 / POCO F3 iOS port](https://github.com/xiongnemo/hakios-alioth). Hold
a card against the back of the phone and it shows what the card itself keeps: its number, balance and recent history.

It talks to the port's own NFC driver (`/dev/hakios-nfc`, the kernel's NCI driver for the phone's NXP SN100 chip),
not to Apple's Core NFC, so it works only on that port, with kit 1.8 or later (or any kernel booted with `nfc=2`).

| Card | What it shows |
|---|---|
| Bank cards (EMV: Visa, Mastercard, UnionPay, Amex, JCB, eftpos …) | Every payment application on the card, the card number (masked until you tap it), expiry, the cardholder's name if the card gives it, the card's own transaction log if it keeps one |
| China T-Union (交通联合) | Card number, validity, balance, the last 10 transactions |
| Japan IC: Suica, ICOCA, PASMO, Kitaca, TOICA, manaca, SUGOCA, nimoca, Hayakaken, PiTaPa | Which card, balance, the last 20 records with fares, the balance after each, and the stations' names |
| Opal | Card number, balance, weekly trips, the last tap |
| Myki | The card number only: Myki keeps its balance and trips encrypted |
| Anything else | Its technology and identity |

Each kind has been read from a real card on the phone.

## Read only

- Nothing is written to a card and no PIN is asked for.
- A bank card is read the way a terminal starts a zero-amount enquiry, and the cryptogram it answers with is not kept.
- Nothing read is stored or sent anywhere, and the app has no network access.
- Locked data (Myki's balance, protected files, MIFARE Classic keys) is left alone.

## Build

On macOS, `./build.sh` uses Xcode's clang and iPhoneOS SDK. Elsewhere, give it a clang that targets iOS and links with
ld64, and an iPhoneOS SDK: `CC=xnu-clang SDK=$THEOS/sdks/iPhoneOS16.5.sdk ./build.sh`. It needs Python 3, which
turns the station tables into the app's `stations-jp.bin`. With `ldid` on the PATH, the app gets an ad-hoc signature.
The IPA is in `build/`.

`bash tests/run.sh` runs the card library (`lib/`, plain C) against simulated cards (109 checks) with ASan and UBSan,
on Linux or macOS. `cli/nfcread.c` is the same library as a command-line tool for the phone's shell.

Releases (tags `v*`) are built by GitHub Actions on macOS, with `NFCReader-<version>.ipa` attached. They are not
signed by Apple: they are for the K40 port, which installs apps without Apple's signature.

## Adding a card

Each kind of card is one `lib/reader_*.c` with a `struct card_reader`, listed in `lib/readers.c`. `lib/card.h`
describes what a module fills in. `lib/desfire.h`, `lib/felica.h` and `lib/pboc.h` hold what DESFire cities, FeliCa
cards and China's city cards share.

## Licence

GPL-3.0-or-later (`LICENSE`).

The station names of Japan's IC cards are Metrodroid's Suica tables, which are GPL-3.0-or-later. They come from FareBot
and the IC SFCard Fan volunteers, and the English names are machine translations. See `data/DATA-NOTICE.md`.

The card formats of Opal, Myki and the Japan IC cards are as documented by [Metrodroid](https://github.com/metrodroid/metrodroid).
The code here is our own.
