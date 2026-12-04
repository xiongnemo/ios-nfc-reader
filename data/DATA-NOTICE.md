# The station tables in `data/`

`suica_rail.mdst` and `suica_bus.mdst` are the station tables of
[Metrodroid](https://github.com/metrodroid/metrodroid) (`mdst/`), unchanged. Metrodroid says of its MdST files that they
are "licensed under the same terms as Metrodroid (GPLv3+)": GPL-3.0-or-later, the licence of this whole repository
(`LICENSE`).

Where the data comes from, as far as it is known:

- Metrodroid converted them from FareBot's `felica_stations.db3` (FareBot, GPL-3.0,
  https://github.com/codebutler/farebot).
- FareBot built that database from the station code lists of **IC SFCard Fan** (DENNO NET, `denno.net/SFCardFan`, a
  registry the volunteers of which collected the codes; offline since about 2021) for the rail stations, and from
  Kazzz's nfc-felica (`nfcfelica-iruca.csv`) for the bus stops.
- The **English names are machine translations** (FareBot made them with an online translator); the Japanese names are
  the volunteers' own.

The IC SFCard Fan data never had a licence text of its own. Its makers asked, by the reports of those who used it, that it
not be sold or distributed for a fee. NFC Reader is free and keeps it that way: please do the same with anything made
from these tables.

`tools/mdst2tab.py` turns them into `stations-jp.bin` at build time (the ids and the names only). Bus stops whose code
several operators share are left out (a card's bus record cannot tell them apart): those show as codes.
