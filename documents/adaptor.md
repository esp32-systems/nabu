# The NABU Internet Adapter : what it does, and where it gets things

Phase 9 of `plan.md` : find out what a real Internet Adapter does beyond the boot protocol, so the built-in adaptor can do the same. Written 12th December 2026.

## How this was found out

- **The current Internet Adapter** (DJ Sures, version 2026.12.07.00, `https://cloud.nabu.ca/linux-x64.zip`). It is closed source : the GitHub repository `DJSures/NABU-Internet-Adapter` holds only a README. The web addresses inside the program were read from its strings. It was then run once, for 10 seconds, with no display (`-n`) and a new configuration file (`-c`). It made `NABU Internet Adapter/Cache`, `Local Source` and `Store` folders, and at once downloaded `HomeBrew/titles/filesV3.json`, `Version.txt`, `News.json` and `CPM/allYourCPM.zip` into the cache, which confirms those addresses. It wrote no configuration file, so it is not known whether it was listening for TCP. Its replies to a NABU have not been seen.
- **The nabunetwork.com adaptor** (v2.0, May 2023, open source, `https://www.nabunetwork.com/download-manager.php?id=67`, the `nabunetwork/Adaptor` project). It is an earlier, separate adaptor : the boot protocol, RetroNET's file store, NHACP and a "headless" menu.
- **The live files** on cloud.nabu.ca and nabu.ca, fetched on 12th December 2026.
- **The RetroNET Protocol Definition** (DJ Sures, cloud.nabu.ca/docs), already in `plan.md` 3.4.
- **Running programs** in this emulator, with its HCCA log (`-hccalog`), to see what they ask the adaptor for.

## Where the Internet Adapter gets things

| What | From |
| --- | --- |
| Cycle segments | `https://cloud.nabu.ca/<cycle>/XXXXXX.pak`, where `<cycle>` is the catalogue's `Filename` : `cycle 1 raw` ... `cycle 4 raw`, and **`cycle DJ raw`** for DJ's Playground (not `cycle 5 raw`). |
| A program channel (homebrew, games, demos ...) | `https://cloud.nabu.ca/HomeBrew/titles/<Filename>`, a `.nabu` file. It is served as segment 000001 (see below). nabu.ca serves the same files. |
| The channel catalogue | `https://cloud.nabu.ca/HomeBrew/titles/filesV3.json` |
| News | `https://cloud.nabu.ca/News.json` |
| The latest version | `https://cloud.nabu.ca/Version.txt` (`2026.12.07.00` today) |
| Cloud CP/M's files | `https://cloud.nabu.ca/allYourBase.zip`, `https://cloud.nabu.ca/CPM/allYourCPM.zip` |
| Multiplayer games | something under `https://nabu.ca/multiplayer.` (the rest of the address is built at run time ; not yet known) |
| Weather | open-meteo.com (geocoding, then the forecast) |

These answer the questions in `plan.md` 5.3.

## A channel is a choice of segment 000001

In both adaptors, choosing a channel only changes where segments come from :

- **A cycle** : every segment comes from that cycle's directory.
- **A program** : its `.nabu` file is sent as segment 000001, so the ROM loads it and runs it at 140Dh. This is the same as a quickload, except that it comes over the HCCA. Anything more it needs, it asks for through RetroNET.

The NABU then has to be reset (or asks the adaptor to change the channel, and resets itself) to load the new 000001.

## The catalogue : filesV3.json

`{ "Items": [ category, ... ] }`. On 12th December 2026 it had 15 categories and 251 programs :

| Category | Programs |
| --- | --- |
| NABU Cycles | 5 (all `cycle ... raw`) |
| RetroNET | 8 |
| Games | 33 |
| Multiplayer | 28 |
| Demos | 16 |
| Emulators | 3 |
| Utilities | 10 |
| Plugin Demos | 2 |
| Headless Menus | 9 (`IsHeadless` true) |
| FujiNet | 4 |
| MSX Ports | 100 |
| Coleco Ports | 9 |
| Games By DJ | 17 |
| ProductionDave | 5 |
| Intangybles | 2 |

Apart from the cycles, every program is one `.nabu` file.

A category has `Title`, `Description`, `IsLocal` and `Files`. Each file has :

| Field | |
| --- | --- |
| `Title`, `Description`, `Author` | Text |
| `Filename` | `cycle N raw` for a cycle, otherwise the `.nabu` file's name under `HomeBrew/titles/` (some are in subdirectories, such as `gtamp/...`) |
| `Default` | The default channel : **cycle 1** in the real adaptor (this emulator uses cycle 2 for now) |
| `IconTilePattern`, `IconTileColor` | Base64, 32 bytes each : a 16×16 icon as four 8×8 TMS9918A characters, with their pattern and colour bytes |
| `IsHeadless` | A headless menu program (below) |
| `IsLocal` | From the adaptor's own disk |

This maps directly onto RetroNET's adaptor control commands : BAh 00h/01h/0Dh are the categories (count, name, description), and BAh 18h-1Eh are the programs in one (count, name, set selection, description, author, icon colour, icon pattern).

## News : News.json

`{ "NewsItems": [ { "Published", "Title", "Content", "IconTileColor", "IconTilePattern" }, ... ] }`. These are BAh 07h, 0Bh, 0Ch, 0Eh-13h.

## Headless menus

The "Headless Menus" are NABU programs that show the catalogue and let the user choose a channel. They ask the adaptor for it through BAh, so no menu is needed on the PC side. Once the built-in adaptor answers BAh, one of these can be the default 000001, and the user chooses channels on the NABU itself, as with the real adaptor.

The nabunetwork.com adaptor had its own, simpler headless protocol : 20h (count of a menu's items), 21h (an item), 22h (choose a cycle), 23h (set a path). The current adaptor uses BAh instead.

## What programs ask for

| Program | Asks for |
| --- | --- |
| The ROM, and the cycles' menus | Only the boot protocol, 81h-85h. |
| Crypt Raiders (Multiplayer, `CRYPTRAIDERS.NABU`) | BAh 16h, the adaptor's version string, first. |

## Details of the boot protocol

- After the adaptor replies 90h ("not found"), the NABU sends 10h 06h. The nabunetwork.com adaptor reads them ; MAME's adaptor does not, so it takes them as commands. The built-in adaptor now reads them.
- The nabunetwork.com adaptor also answers some single bytes : 1Eh (10h E1h), 05h (E4h), 0Fh (nothing). It replies 10h 06h to a command it does not know. None of these has been seen from a program yet.

## Checking the built-in adaptor

`-adaptor host:port` (PC only) sends the HCCA's bytes to an external adaptor instead, and `-hccalog <file>` logs every byte both ways. A small test adaptor (the boot protocol and stored `.pak` files) was run over TCP. The ROM's boot through it and through the built-in adaptor gave the same 55,387 bytes. The only difference was the seconds in the time segment, as the two runs were at different times.

Still to do : run the real Internet Adapter, set up for TCP (its settings are made in its own display, then saved to the configuration file), with this emulator's `-adaptor 127.0.0.1:<port>` and `-hccalog`. That will show its replies to BAh and the other RetroNET commands byte for byte. Until then, phase 10 works from the RetroNET document.

## The built-in adaptor's RetroNET (phase 10)

| Commands | | Notes |
| --- | --- | --- |
| A3h-B6h, DCh, DDh, E7h, E8h | The file store | In `nabu/store` on the storage, upper case. A drive (`Z:`) is ignored, `\` and `/` both separate directories, `..` is refused. `http://` and `https://` names are downloaded and kept in memory while open. Open files are held whole in memory, and written back on close, on a NABU reset, after half a second with nothing from the NABU, and before any command that uses a name. The storage keeps no times, so the file details give the present time. |
| D0h-D4h | TCP client | At most 8 connections, each with a 16K receive buffer. |
| D5h-D8h | The adaptor's own TCP server | Not done : no clients, nothing to read, writes dropped. |
| BAh 00h-1Eh | Catalogue, news, OS, date and time, version | The version given is `2026.12.07.00`, the real adaptor's whose behaviour this follows. 1Ah (choose) sets the channel. |
| BAh 20h-23h | Weather, its icons, its location ; the version as a number | Not in the specification, but in NABU-LIB's `RetroNET-IAControl.h`. From open-meteo.com, kept for 30 minutes. The icons are this emulator's own. |
| DAh, DBh | Printer, punch | Added to `PRINTER.TXT` and `PUNCH.TXT` in the store. |
| DEh, DFh | CP/M drives | Answer "CP/M drives are not in this emulator". |
| EFh | Multiplayer (Crypt Raiders, probably all the Multiplayer category) | Not published : not done. |
| F2h | Plugins (the real adaptor's PluginSDK) | Not done. |
