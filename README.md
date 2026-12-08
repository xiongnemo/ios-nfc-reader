English | [中文](README.zh.md)

# NFC Reader

A read-only NFC card reader for [hakios-alioth](https://github.com/xiongnemo/hakios-alioth) -- iOS 16.5 on the Redmi
K40 / POCO F3 / Xiaomi Mi 11X. Hold a card against the back of the phone and it shows what the card itself keeps: its
number, balance and recent history.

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

## Install

Download `NFCReader-<version>.ipa` from [Releases](https://github.com/xiongnemo/ios-nfc-reader/releases). It is not
signed by Apple: it is for the port, which installs apps without Apple's signature. Either

- put it in the `apps` folder of the package the kit's `assemble` made (the folder with `start.bat`): it is installed
  at every boot, over your local network; or
- on the phone, open the **IPA Installer** app and give it the IPA's download link (or open the `.ipa` in Safari or
  Files and share it to IPA Installer).

On the port iOS's data is in RAM by default, so an app installed on the phone is gone after a restart; the `apps`
folder puts it back at every boot.

## Build

```sh
./build.sh                                                   # macOS with Xcode (what GitHub Actions runs)
CC=xnu-clang SDK=$THEOS/sdks/iPhoneOS16.5.sdk ./build.sh     # a clang that targets iOS and links with ld64, an iPhoneOS SDK
```

It needs Python 3, which turns the station tables into the app's `stations-jp.bin`. With `ldid` on the PATH, the app
gets an ad-hoc signature. The IPA is in `build/`. The developer builds it in WSL 1 (Debian) on Windows 10 with
hakios-alioth's toolchain (`xnu-clang` after `source xnu-env.sh`) and Theos' iPhoneOS 16.5 SDK.

`bash tests/run.sh` runs the card library (`lib/`, plain C) against simulated cards (109 checks) with ASan and UBSan:
GitHub Actions runs it on macOS before every build, the developer in WSL 1. `cli/nfcread.c` is the same library as a
command-line tool for the phone's shell.

GitHub Actions builds the IPA on every push (the run's artifact); a tag `v<version>` publishes it on Releases as
`NFCReader-<version>.ipa`.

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
