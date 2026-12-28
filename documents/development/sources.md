# Sources

The emulator was written from the documents and information below. No code was copied from another emulator. MAME and the open Internet Adapter were used only for facts : the wiring, port numbers, bit layouts and protocols.

## Documents

| Document | Used for |
| --- | --- |
| *NABU Technical Manual* (cloud.nabu.ca/docs/Nabu_PC_Technical_Specifications.pdf, via nabu.ca/nabu-technical-documents) | The main hardware reference : clocks, the port map, the control register, interrupt priorities, the AY-3-8910's port A and B bits, the keyboard's protocol and codes, the joystick bytes |
| *NABU Computer Technical Manual*, by MJP (cloud.nabu.ca/docs) | A cross-check of the above |
| *NABU PC Network Adapter Protocol Specification*, by DJ Sures (nabu.ca/docs) | The protocol the ROM speaks to the adaptor over the HCCA |
| *NABU RetroNET Command Protocol Specification* (version 2026.02.14.01), by DJ Sures (cloud.nabu.ca/docs) | RetroNET : the file store, TCP, adaptor control, the printer |
| NABU-LIB, by DJ Sures : `NABULIB/RetroNET-IAControl.h` (github.com/DJSures/NABU-LIB) | Adaptor control commands newer than the specification : the weather (BAh 20h-22h) and the version number (23h), and the buffer sizes for each string |
| *NHACP* specification, version 0.1 (github.com/NHACP-IF/NHACP-specification) | The other protocol for files, and its CRC |
| NABU-LIB : `RetroNET-FileStore.c` and `.h` | Changing a file's size, directories, names, the disk's room, and the server's commands |
| *NABU Operating System* manual (June 1984) | The DOS calls, to find out what programs were doing |
| ROM disassemblies (nabu.ca/docs) : `NabuPC-U53-90020060-RevA-2732-annotated.txt`, and the boot segment `000001-annotated.txt` | What the ROM does : its start, the LEDs, the handshakes with the adaptor, the CRC check, where a segment is loaded |
| nabu.ca : the boot process, and the Internet Adapter plugin pages | The boot sequence, the warm-reset markers, the plugin command (F2h) |
| The TMS9918A data manual (Texas Instruments) | The VDP |
| The AY-3-8910 data manual (General Instrument) | The sound chip |
| The Olimex ESP32-P4-PC user manual | The board |

## Other sources

| Source | Used for |
| --- | --- |
| MAME, the NABU PC driver (github.com/brijohn/mame, branch `nabupc_wip` : `nabupc.cpp`, `bus/nabu/adapter.cpp`, the HLE keyboard and joystick) | Information only. The F9318 priority encoder and the IM 2 vector, the HCCA's set-up, the keyboard's function, the adaptor's replies, `.pak` files and their CRC, the time segment |
| The nabunetwork.com Internet Adapter (v2.0, open source) | Information only. The boot protocol's details (reading the NABU's 10h 06h after "not found"), the file store's behaviour, the FileDetails layout |
| The current NABU Internet Adapter (DJ Sures, 2026.12.07.00, closed source) | The web addresses it uses (read from its program, and seen when it was run once) : the catalogue, news and version files. `documents/adaptor.md` |
| cloud.nabu.ca | The cycles (`cycle N raw/XXXXXX.pak`), the programs (`HomeBrew/titles/`), the catalogue (`filesV3.json`) and the news (`News.json`), used by the emulator as it runs |
| open-meteo.com | The weather (geocoding and forecasts), used by the emulator as it runs, as the real adaptor does |
| commander-x16, `2750120` (the owner's) | common, display, usb, hid, keyboard, sound, storage, roms, network, the build and the runtime |
| aquarius-plus, `9bd64d0` (the owner's) | The Z80, its debugger and `z80gen.py` ; the menu, settings and much of `control` and `control.py`, by way of the Enterprise |
| pugputer (the owner's) | The TMS9918A modes were checked against its V9958 |
| c65-emulator, enterprise-plus and commodore-256 (the owner's) | What this was first made from |
| ZEXDOC and ZEXALL, by Frank Cringle | Testing the Z80 |

## Software used for testing

From cloud.nabu.ca : cycles 1 and 2 (the menus, World of Games, Circus Charlie, Antarctic Venture), DJ's headless menu, Remote FS Test, RetroNET Chat, Weather, Crypt Raiders. `snake.nabu`, from the MAME NABU set.

## The licence, and what may be published

- **MIT** (`LICENSE`), with the parts by others in `NOTICE`. No code is from MAME or any other emulator.
- **The ROM was committed until 25th December 2026** (`documents/roms/nabupc-u53-90020060-reva-2732.bin`), and built in as C. It came out of the whole history on 25th December 2026.
