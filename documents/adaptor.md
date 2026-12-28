# The NABU Internet Adapter : what it does, and where it gets things

Phase 9 of `development/plans.md` : find out what a real Internet Adapter does beyond the boot protocol, so the built-in adaptor can do the same. Written 12th December 2026.

## How this was found out

- **The current Internet Adapter** (DJ Sures, version 2026.12.07.00, `https://cloud.nabu.ca/linux-x64.zip`). It is closed source : the GitHub repository `DJSures/NABU-Internet-Adapter` holds only a README. The web addresses inside the program were read from its strings. It was then run once, for 10 seconds, with no display (`-n`) and a new configuration file (`-c`). It made `NABU Internet Adapter/Cache`, `Local Source` and `Store` folders, and at once downloaded `HomeBrew/titles/filesV3.json`, `Version.txt`, `News.json` and `CPM/allYourCPM.zip` into the cache, which confirms those addresses. It wrote no configuration file, so it is not known whether it was listening for TCP. Its replies to a NABU have not been seen.
- **The nabunetwork.com adaptor** (v2.0, May 2023, open source, `https://www.nabunetwork.com/download-manager.php?id=67`, the `nabunetwork/Adaptor` project). It is an earlier, separate adaptor : the boot protocol, RetroNET's file store, NHACP and a "headless" menu.
- **The live files** on cloud.nabu.ca and nabu.ca, fetched on 12th December 2026.
- **The RetroNET Protocol Definition** (DJ Sures, cloud.nabu.ca/docs), already in `development/plans.md` 3.4.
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

These answer the questions in `development/plans.md` 5.3.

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
| D5h-D8h | The adaptor's own TCP server | Off, unless it has a port (`-server`, or the menu). What the NABU sends goes to everyone connected. |
| BAh 00h-1Eh | Catalogue, news, OS, date and time, version | The version given is `2026.12.07.00`, the real adaptor's whose behaviour this follows. 1Ah (choose) sets the channel. |
| BAh 20h-23h | Weather, its icons, its location ; the version as a number | Not in the specification, but in NABU-LIB's `RetroNET-IAControl.h`. From open-meteo.com, kept for 30 minutes. The icons are this emulator's own. |
| DAh, DBh | Printer, punch | Added to `PRINTER.TXT` and `PUNCH.TXT` in the store. |
| DEh | CP/M drives | Answers "CP/M drives are not in this emulator". |
| DFh | A file's size | Sets it (more is filled with 0s), or takes some off the end. |
| EAh, EBh, ECh | Directories | Make one, delete it if it is empty, and whether it is there. In `nabu/store` too. |
| EDh | The network | A name's address, and the room on the disk. A ping always says that there was no reply. |
| EEh | The remote shell | Always refused. |
| 8Fh | NHACP | Version 0.1 (`github.com/NHACP-IF/NHACP-specification`), with or without its CRC : the system's session, and programs'. Files are in `nabu/store`, and web pages can be read. 83h, at the ROM's start, ends every session. |
| EFh | Multiplayer (Crypt Raiders, probably all the Multiplayer category) | `adaptor_multiplayer.c` : every sub-command is answered "offline" (02h) in its published layout (below). Crypt Raiders shows "CONNECT: OFFLINE" and the error text, then "Press a key". |
| F0h, F1h | Speech recognition, the audio recorder (the PC's microphone) | `adaptor_speech.c`, from NABU-LIB's `RetroNET-Speech.h` and `RetroNET-AudioRecorder.h` : starting either answers "unsupported" (02h), anything after it "not initialised", with the published replies (nothing heard, every slot empty). A sound never starts playing, so the recorder's streaming is not needed. Checked : Voice Test and the Audio Recorder show the error, Spell Shout goes on to its keyboard controls. |
| F2h | Plugins (the real adaptor's PluginSDK) | `adaptor_multiplayer.c` : the plugin manager (id 0) says no plugin is found ; a request to any other plugin is logged and not answered, as the real adaptor does. |

## Multiplayer (EFh) and plugins (F2h) : what is published

Found 13th December 2026 in DJ Sures' NABU-LIB (`github.com/DJSures/NABU-LIB`, `NABULIB/RetroNET-Multiplayer.h`, v2026.11.10.00, and `RetroNET-Plugin.h`, v2026.12.07.00). The headers give every byte between the NABU and the adaptor. The adaptor's side, to the nabu.ca multiplayer server, is in `retronetMultiplayerManual.md` "in the Internet Adapter repository", which is not public (that repository holds only a README). Sample programs : `Multiplayer/chat`, `tictactoe`, `hockey`.

**Why it matters now.** A program asks BAh 16h for the version first, and sends EFh only if it is at least `2026.11.10.00` (F2h : `2026.12.07.00`, F0h : `2026.11.29.01`, F1h : `2026.11.30.00`). The built-in adaptor says `2026.12.07.00`, so every one of these programs goes on to send the command, and then waits for ever for a reply. That is what Crypt Raiders does.

**Multiplayer.** Each request is EFh, a sub-command, its arguments ; the adaptor always replies with a fixed layout. All numbers little-endian. A string is a length byte then the characters. A code is 5 bytes, 00h-padded. `r` is a result code : 00h OK, 01h not initialised, 02h offline, 03h unknown game, 04h not found, 05h full, 06h bad code, 07h started, 08h not host, 09h not in session, 0Ah bad argument, 0Bh rate limit, 0Ch too large, 0Dh kicked, 0Eh outdated, 0Fh name, 10h busy, 11h timeout, 12h locked.

| Sub | Call | NABU sends | Adaptor replies |
| --- | --- | --- | --- |
| 00h | init | game id (2), library version (1, now 1) | r, protocol version, game's max players, max packet (2) |
| 01h | shutdown | | r |
| 02h | player name | | 16 bytes |
| 03h | last error | | 64 bytes of text |
| 10h | list sessions | filter (00h all, 01h joinable) | r, count |
| 11h | session info | index | 128 bytes (below) |
| 12h | session by id | session id (2) | 128 bytes |
| 20h | create | max players, flags, code (5), player name, session name, description | r, session id (2), my id |
| 21h | join | session id (2), code (5), player name | r, my id |
| 22h | quick join | max players, flags, player name | r, session id (2), my id, created |
| 23h | leave | | r |
| 30h | status | | 12 bytes : state, flags, my id, host id, player mask (2), count, roster rev, data rev, packets waiting, chat waiting, end reason |
| 31h | player | player id | 32 bytes : id, flags, ping (2), score (4), data (8), name (16) |
| 32h | ready | 0/1 | r |
| 33h | player data | 8 bytes | r |
| 34h | set session data | offset, length, bytes | r |
| 35h | session data | | 16 bytes |
| 36h | start (host) | | r |
| 37h | start info | | 12 bytes : seed (4), start time (4), player mask (2), count, 0 |
| 38h | end (host) | winner mask (2), flags | r |
| 39h, 3Ah, 3Bh | kick, lock, set host | id / 0-1 / id | r |
| 40h | send | target, channel, length (2), bytes | r |
| 41h | receive | max length (2) | length (2) ; if not 0 : from, channel, bytes (at most max length) |
| 42h | peek | | length (2), from, channel |
| 43h | flush | | r |
| 44h | send and receive | as 40h, then max length (2) | r, then as 41h |
| 50h | chat send | string (127) | r |
| 51h | chat receive | | length ; if not 0 : from, name (16), text (length) |
| 60h, 61h | time, ping | | 4 bytes ms ; 2 bytes ms |
| 70h, 71h | score, status text | score (4) / string (63) | r |
| 72h | submit score | board, score (4), name | r, rank (2) |
| 73h, 74h | leaderboard count, row | board / board, index | r, count / 24 bytes : rank (2), score (4), name (16), 0 (2) |
| 78h, 79h | cloud save write, read | slot, length (2), bytes / slot, max length (2) | r / length (2), bytes |

Session info (128 bytes) : session id (2, 0 = none), state, flags, max players, count, age in seconds (2), session data (16), host name (16), name (24), description (64). States : 0 none, 1 lobby, 2 in game, 3 ended, 4 closed. Targets : 00h-0Fh a player, FFh the others, FEh all, FDh the host. Channel 0 is reliable and in order ; 1-255 keep only the latest packet from each sender.

**Plugins.** F2h, the plugin id (2), then the plugin's own protocol. The manager is id 0 : 00h id (2) asks for a plugin's status (reply 9 bytes : status, then major, minor, build, revision, 2 each ; status 01h is "not found") ; 01h id (2) asks for its name (a length, then the characters). A program asks for the status first and talks to a plugin only after 00h, so answering "not found" is enough for programs to carry on. Plugin 0001h is the sample "Echo" (00h answers 55h) ; 0002h is the maths plugin of `RetroNET-Math.h`.

**What this allows.** (a) Done, 13th December 2026 : answer every EFh sub-command with "offline" (02h) and zeros in the published layout, and F2h 0 with "not found", so programs show their own error instead of hanging. (b) Later : a multiplayer server of this emulator's own (on the PC, reached from both PCs and boards), so two copies of the emulator can play each other. Crypt Raiders' game id would be ignored. (c) Playing with real NABUs on nabu.ca needs the server protocol, which is not published.
