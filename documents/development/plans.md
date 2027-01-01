# Plans

## Following the reference design (25th December 2026)

The owner asked for each system to be brought up to `common/reference.md`.

- [x] The layout, the build, and the shared parts
- [x] The ROM as a file on the SD card
- [x] The Z80 compared with the other systems' : the Aquarius+'s is used, with the LD H,H break added
- [x] The network : the X16's is used, with redirections added
- [x] Print Screen, Scroll Lock, Ctrl-F12 and Ctrl-Escape
- [x] The menu, settings and options
- [x] `control.py`
- [x] The documents, `NOTICE`, and GitHub's build
- [x] Eight programs compared, before and after, on the PC
- [x] Built for the board
- [x] Tried on the board, and its speed measured

### Put off till later

- **The ROM** came out of the whole history on 25th December 2026. Nothing else is put off.
- **The Aquarius+'s Z80 could have `Z80_LDHH()` too**, so that they stay the same. That is another project, so it wasn't changed.

---

What follows is the first plan, from 12th December 2026, as it was. Names of files and keys in it are those of the time.

## NABU PC emulation : the first plan

#### An emulation of the NABU Personal Computer on the Olimex ESP32-P4-PC, talking to the NABU network over the internet

### 1. Aim

Emulate the NABU PC (1983) well enough that its own boot ROM starts, finds a network adaptor, and loads and runs programs from the NABU network, which now lives on the internet. Like the sibling projects, it is one set of library code that builds two ways. **Both builds are stand-alone emulators** : the network adaptor (an Internet Adapter) is built into the emulator, which talks to the internet itself, so no other program or PC is needed.

- **The board** : the Olimex ESP32-P4-PC (Rev D, 360MHz, 32MB PSRAM), with HDMI out, a USB keyboard, USB gamepads, the SD card and **wired Ethernet** (checked working on 12th December 2026 : DHCP, DNS and HTTPS all fine).
- **The PC** : an SDL3 window, with the same menu, debugger and network code, and command-line options for everything the menu does.

It is a basic emulation of the hardware, not a cycle-exact one, in the same style as enterprise-plus. The keyboard's own processor (an 8-bit MCU with ROM 90020070) is **not** emulated. Only what it does is : it turns key presses and joystick movements into the bytes it would have sent down the serial link.

### 2. Sources

| Source | Used for |
| --- | --- |
| https://nabu.ca/nabu-technical-documents : *NABU Technical Manual* (cloud.nabu.ca/docs/Nabu_PC_Technical_Specifications.pdf) | Clocks, port map, control register, interrupt priorities, port A/B bits, keyboard protocol, error codes, joystick byte format. **The main hardware reference.** |
| *NABU Computer Technical Manual by MJP* (cloud.nabu.ca/docs) | Fuller detail; a cross-check. |
| *NABU PC Network Adapter Protocol Specification* (DJ Sures, nabu.ca/docs) | The adaptor protocol the ROM speaks over the HCCA. |
| *NABU RetroNET Protocol Definition* (DJ Sures, cloud.nabu.ca/docs) | The commands that modern NABU programs send to an Internet Adapter (files, TCP, channel lists). |
| ROM disassemblies (nabu.ca/docs) : `NabuPC-U53-90020060-RevA-2732-annotated.txt`, `...-RevB-2764-annotated.txt`, `000001-annotated.txt` (the boot loader segment) | What the ROM actually does : how it polls, the handshakes, the CRC check, the loading address. |
| https://nabu.ca/nabu-pc-boot-process, https://nabu.ca/ia-plugin-nabu-side | Boot sequence, warm-reset markers, the IA plugin (`0xF2`) protocol. |
| MAME fork https://github.com/brijohn/mame/tree/nabupc_wip : `src/mame/nabu/nabupc.cpp`, `src/devices/bus/nabu/adapter.cpp`, `ctrl/hlekeyboard.cpp`, `ctrl/joystick.cpp`, `option.cpp`, `fdc.cpp` | Working reference for the wiring : the F9318 priority encoder, IM2 vector, HCCA UART set-up, the HLE keyboard (exactly the "functionality, not the processor" approach), the built-in adaptor's state machine, .pak parsing and CRC, the time segment. |
| `~/Downloads/nabu-mame-2026-11-15.zip` | The ROM images (`roms/nabupc/*.bin`), `snake.nabu`, floppy images, and a Linux `mame` binary to compare against. |
| Sibling projects in /aux/claude | The board environment, Z80, display, USB HID, sound, storage, menu and debugger code (section 4). |

As with the siblings, code is not copied from MAME. It is used, with the documents, to write new code. Everything used goes in `documents/sources.md`.

### 3. The Hardware Being Emulated

#### 3.1 Summary

| Part | Chip | Ports | Notes |
| --- | --- | --- | --- |
| CPU | Z80A | | 3.579545 MHz (10.738635 MHz crystal ÷ 3). Interrupt mode 2. |
| RAM | | | 64K. |
| ROM | 2732 / 2764 | | The 4K RevA ROM (`nabupc-u53-90020060-reva-2732.bin`) to start with; the 8K ROMs later. It is at 0000h when the control register's bit 0 is 0. Writes always go to RAM, and reads return RAM once the ROM is switched off. |
| Control register | 74LS273 | 00h (write) | D0 ROM select (1 = ROM off), D1 video switch, D2 printer strobe, D3 green LED (Check), D4 red LED (Alert), D5 yellow LED (Pause). |
| Sound / status | AY-3-8910 at 1.789772 MHz | 40h data (read/write), 41h address latch | Port A (R14) = interrupt mask, an output. Port B (R15) = status, an input. |
| HCCA | TR1863 UART | 80h (read/write) | 8N1, 111,860 baud (1.79 MHz ÷ 16) : about 11,186 bytes a second each way. The link to the network adaptor. |
| Keyboard | 8251A USART | 90h data, 91h status / command | Receive only, 8N1, from the keyboard's serial link. Status bit 1 = RxRDY. |
| Video | TMS9918A | A0h data, A1h control | 16K VRAM, 256×192, 15 colours, 32 sprites. Its frame interrupt goes into the priority logic. |
| Printer | 74LS273 | B0h (write) | Data latch. Strobe on control D2, busy on port B D4. |
| Option slots | 4 × card | C0h-CFh, D0h-DFh, E0h-EFh, F0h-FFh | Floppy controller, RS-232, hard disk… (later, section 6). |

The site's annotated RevA ROM listing gives a different order for the control register bits (LEDs on D2-D4, strobe on D5). The Technical Manual and MAME agree with the table above, so those are used. **Checked in phase 2 :** the ROM's error handler (04A6h) ORs 10h into the control register. With the manual's order that lights the red Alert LED on an error, which is what an alert LED is for. Running the ROM, the LEDs go : all off (02h at reset), all lit (3Ah) while it waits for the debug key sequence, green and yellow (2Ah) for the checksum, green (0Ah) when it has passed, then green and red (1Ah) as the video RAM test fails (no TMS9918A yet). The manual's order is right.

#### 3.2 Interrupts

Eight sources go into an F9318 (74348-type) priority encoder. Each source is gated by one bit of PSG port A.

| Priority | Source | Port A bit |
| --- | --- | --- |
| 0 (highest) | HCCA receive data ready | D7 |
| 1 | HCCA transmit buffer empty | D6 |
| 2 | Keyboard RxRDY | D5 |
| 3 | VDP frame | D4 |
| 4-7 | Option cards J9-J12 | D3-D0 |

**Port B (status)** : D0 = an interrupt is requested, D1-D3 = the number of the highest-priority request, D4 = printer busy, D5 = HCCA framing error, D6 = HCCA overrun.

**IM2 vector** : the low byte is `portB & 0x0E`, i.e. priority × 2. Software points I at a table of eight vectors.

**The ROM polls.** It never enables Z80 interrupts. It sets the mask in R14 and reads R15 for the request bit and priority. So the port B status byte must be worked out every time an interrupt line or the mask changes, **whether or not interrupts are enabled**. MAME does this in `update_irq()`. Later programs (the IA menu, RetroNET programs) use real IM2 interrupts with an HCCA receive buffer.

#### 3.3 Keyboard (its function, not its processor)

The keyboard sends single bytes at 6,992 baud (the MAME HLE uses 9,600; the timing is not critical) to the 8251A:

- **Ordinary keys** : ASCII. Shift and Caps Lock apply as usual. CTRL clears bits 5-6 (CTRL-A = 01h). They auto-repeat.
- **Special keys** are sent on press and on release. The release code is the press code + 10h. These keys are : → E0, ← E1, ↑ E2, ↓ E3, |||> E4, <||| E5, NO E6, YES E7, SYM E8, PAUSE E9, TV EA. Release codes run F0-FA.
- **Joysticks** : 80h (joystick 1) or 81h (joystick 2), then one data byte `101F URDL` (A0h + Fire 10h + Up 08h + Right 04h + Down 02h + Left 01h). Both are sent again on any change.
- **Status** : 95h at power-up/reset, then 94h (watchdog) about every 3.7 seconds while idle. 90h-93h are error codes and are never sent.

**PC keyboard mapping** (as in MAME's HLE, by character, not by position) :

| PC | NABU |
| --- | --- |
| Arrow keys | Cursor keys |
| F1 | YES |
| F2 | NO |
| F3 | TV |
| F4 | SYM |
| Page Up | <\|\|\| |
| Page Down | \|\|\|> |
| Pause | PAUSE |
| Enter | GO |
| Backspace | DEL |

F10 is the debugger, as in the siblings (F6 for a while on 12th December 2026, then moved back) and F12 will be the menu. Every key is listed in `documents/keyboard.md`. Gamepad 1 is joystick 1 and gamepad 2 is joystick 2, using the existing HID gamepad code. A keyboard alternative for joystick 1 is an option, but it is off by default, because the arrow keys are real NABU keys.

#### 3.4 The HCCA and the network adaptor protocol

The ROM speaks this protocol over port 80h. It is the same whether the adaptor is the original cable box, an Internet Adapter on a PC, or one built into this emulator.

| NABU sends | Adaptor replies | Meaning |
| --- | --- | --- |
| 83h | `10 06 E4` | Is the adaptor present? |
| 82h, then 01h | `10 06`, then the status byte, then `10 E1` | Status. Bit 7 of the status byte = "ask for a channel code". |
| 85h, then 2 channel bytes | `10 06`, then `E4` | Set the channel. |
| 81h, then 8Fh 05h | `10 06`, then `E4` | Session set-up. |
| 84h, then packet number + 3-byte segment ID (low byte first) | `10 06`, then `E4`, then `91` (found) or `90` (not found) | Request one packet of a segment. After `91` the NABU sends `10 06`. The adaptor then sends the packet with each 10h doubled, ending `10 E1`. |

A segment is a program file; segment `000001` is the boot loader. A packet is a 16-byte header plus up to 991 bytes of data plus a CRC-16 (CCITT, start value FFFFh, the result inverted, high byte first). In the header, type bit 4 means "last packet". Segment `7FFFFF` is the time : 9 bytes giving the day of the week, a year of 84, the month, day, hour, minute and second.

Segments are fetched from **`https://cloud.nabu.ca/cycle%20N%20raw/XXXXXX.pak`** (N = 1-4; checked on 12th December 2026 : `000001.pak` comes back 200 with about 54KB). These `.pak` files are already split into packets, each with a 2-byte length in front. **cloud.nabu.ca redirects HTTP to HTTPS**, and that is why MAME's `hcca_remote` no longer works : MAME only speaks HTTP. The ESP32 and the PC can both use HTTPS.

**The cycles.** A cycle is a recovered copy of the complete set of programs that the original network sent round and round over the cable : the main menu (segment `000001`) and every program it could load. cloud.nabu.ca lists them as channels 1-4 in its "NABU Cycles" category (credited to NABU Corp., the descriptions quoted from https://nabu.ca/software/1 to /4) :

| Cycle | Name | Where it came from |
| --- | --- | --- |
| 1 | NABU Network '84 Cycle v1 | "The original NABU cycle that was recovered from Leo's collection." |
| 2 | NABU Network '84 Cycle v2 | "The second NABU cycle that Leo was able to recover." |
| 3 | NABU Network '86 Cycle v3 | "The third NABU cycle that Leo and Santo recovered from an old harddrive image." |
| 4 | NABU Network '83 Cycle v4 | "Earliest NABU cycle to date with a trippy graphic on the main menu." |

The numbers give the order they were recovered, not their dates. Channel 5, "DJs Playground Cycle" (DJ Sures), is a test cycle of CP/M programs made into menu programs, served as `cycle DJ raw` (found in phase 9). The menus hold channels such as The NABU Network, Education, Family Fun, World of Games and Home Management (https://cloud.nabu.ca/retronet-pak-files lists one menu : 256 programs, 202 found, 54 missing).

On top of this, modern programs use the **RetroNET** commands, which an Internet Adapter answers. There is no framing : the command byte decides how many argument bytes follow and how many reply bytes go back. Numbers are little-endian, and strings have a 1-byte length in front.

| Commands | What they do |
| --- | --- |
| A3h-B6h, DCh, DDh, E7h, E8h | File store : open, close, size, read, write, append, insert, delete, copy, move, list a directory, file details, seek, lines of text. File names can be `http://`, `https://` and `ftp://` URLs as well as local files. |
| D0h-D4h | TCP client : open a connection, close it, bytes waiting, read, write. |
| D5h-D8h | TCP server hosted by the adaptor. |
| DAh, DBh | Printer and punch output, one byte at a time. |
| BAh + sub-command | Adaptor control : channel lists (parents and children, with descriptions, authors and icons), news, the adaptor's version and OS, the date and time. |
| F2h + 16-bit plugin ID | Plugins. |

**NHACP** (nabud's protocol) is another layer of this kind.

### 4. Structure (Re-using the Sibling Projects)

The layout follows enterprise-plus :

```
Makefile                         make / make emulators / make clean
source/nabu/                the application (board main + PC main)
source/environment/              board.make, emulator.make, board/ (platformio.ini, sdkconfig.defaults)
source/components/
    z80/            from enterprise-plus : tested, passes ZEXDOC and ZEXALL. Re-used as it is.
    tms9918/        new, cut down from pugputer's V9958 (vdp/) : the TMS9918A is its subset.
    ay8910/         new : 3 tones, noise, envelope, ports A and B.
    nabu/           new : memory, control register, interrupt priority (F9318), I/O map, LEDs.
    hcca/           new : the TR1863 at the right byte rate, connected to the adaptor.
    adaptor/        new : the built-in Internet Adapter (section 5) : the boot protocol, segments, RetroNET.
    net/            new : Ethernet bring-up (board), TCP client and server sockets, HTTP/HTTPS GET.
                    The same interface on the PC (BSD sockets + libcurl).
    keyboard/       new NABU HLE keyboard, on the siblings' HID layer.
    display/ hid/ usb/ sound/ storage/ common/   from the siblings, as they are.
source/runtime/                  PC (SDL3) side, as enterprise-plus.
documents/                       plan.md, gettingstarted.md, limits.md, sources.md, library/*.md
```

**Ethernet** uses the set-up proven by the test firmware : IP101 PHY, `ETH_ESP32_EMAC_DEFAULT_CONFIG()` RMII pins (MDC 31, MDIO 52, 50 MHz reference clock in on GPIO50), PHY reset GPIO51, PHY address auto-detected, `CONFIG_ETH_ENABLED` and `CONFIG_ETH_USE_ESP32_EMAC`. GPIO35 (BOOT button) is RMII TXD1, so the button cannot be used. HTTPS on the board uses `esp_http_client` with the ESP-IDF certificate bundle (`esp_crt_bundle`). Time comes from SNTP (needed for TLS and the time segment).

**Tasks on the board** : the emulation runs on one core, as in enterprise-plus. The built-in Internet Adapter and the network run in their own FreeRTOS task. Between that task and the emulation, two ring buffers carry HCCA bytes each way. The emulation never waits on the network, even while the adaptor waits on a download. An HCCA byte arrives in the TR1863's receive register only when the 111,860 baud timing allows, so the ROM's polling loops see real-speed data.

**Display** : 256×192 plus a border. Each line is shown three times, as in the siblings' 720-line HDMI mode. The TMS9918A palette is used, not the V9958's default.

### 5. Talking to the NABU Network : the Built-in Internet Adapter

The emulator has its own Internet Adapter. It runs in the network task and sees only the HCCA byte stream, exactly as a real adaptor at the end of the cable would. It talks to the internet itself : on the board over Ethernet, on the PC through the PC's network. Both builds work alone.

#### 5.1 What it does

| Layer | What it does | Where it gets things |
| --- | --- | --- |
| **Boot protocol** (3.4) | 81h-85h : presence, status, channel, session, packets of segments. | Segments come from **cloud.nabu.ca** over HTTPS (`cycle N raw/XXXXXX.pak`, cycle 1-4) or from the **SD card / PC directory** (`.pak`, `.nabu`, `.npz`; a `.nabu` is split into packets as it is sent). They are cached in PSRAM. The time segment (7FFFFFh) is made from the clock, which SNTP sets. |
| **RetroNET file store** | A3h-B6h, DCh, DDh, E7h, E8h. | Local names map to a directory on the SD card (`/software/nabu/store/`, names in upper case). `http(s)://` names are downloaded into a cache, then read like a file; writes to them are not kept. `ftp://` comes later. |
| **RetroNET TCP client** | D0h-D4h. | Real TCP sockets through `net/`, up to a few handles at a time. Each one has a receive buffer filled by the network task. |
| **Adaptor control** | BAh sub-commands : version (this adaptor's own version text), OS, the date and time, news, channel lists. | Version, OS and time come from the adaptor itself. News and channel lists come from cloud.nabu.ca, in a form still to be found (5.3). |
| **Printer / punch** | DAh, DBh. | Bytes appended to a file on the SD card. |
| **Later** | D5h-D8h (TCP server), F2h plugins, NHACP. | Only if programs that are wanted need them. |

The adaptor has one state machine. In its idle state it looks at the command byte : 81h-85h go to the boot protocol, and RetroNET bytes go to a table giving, for each command, how to read its arguments and what to send back. A command it does not know is logged (with the bytes around it), so the HCCA log shows what to add next.

#### 5.2 Test reference : an external adaptor

So that the built-in adaptor can be checked, the HCCA can also be sent unchanged over TCP to a real Internet Adapter or nabud (`host:5816`, as MAME's `-bitb socket.127.0.0.1:5816`). This is a development option on the command line (`-adaptor host:port`), not a way of running. With the HCCA log on, the same program run both ways should give the same bytes.

#### 5.3 Still to find out

- **Where a real Internet Adapter gets its channel lists, news and homebrew catalogue from.** It is not in the RetroNET document. cloud.nabu.ca is a web application (`/HomeBrew/` is a page, not a file listing). What is known so far : **https://nabu.ca/software holds a machine-readable list (schema.org JSON-LD) of all 250 channels**, each with its name and channel ID : the cycles are 1-5, then Cloud CP/M, Chat, IRC, Weather, and homebrew games, demos and utilities up to ID 258. Each channel page (`/software/<id>`) has a download link (cycle 1's is `/HomeBrew/titles/cycle%201%20raw`) and a browser emulator that boots the real ROM "over an emulated NABU Internet Adapter". That adaptor runs inside the web application, so there is no hosted adaptor to connect to. Still to find out : how a channel's files are fetched, and where the channel descriptions, authors and icons that the BAh commands return come from. Find out by running the Internet Adapter on the PC, with MAME as the NABU, and logging the HTTP(S) requests it makes (or from its documentation). Until this is known, the built-in adaptor offers the four cloud cycles and the SD card's own files.
- Which segment(s) the Internet Adapter sends as `000001` (its own menu program?) and where those come from.
- Whether any of the wanted programs use NHACP rather than RetroNET.

#### 5.4 Quickload

There is also a **quickload** : a `.nabu` file is put straight into RAM at 140Dh, with the ROM off, the 8251 and PSG set up as the ROM leaves them, SP = FFEEh, IM 2, and a start at 1410h (the first 3 bytes are a header). It is for testing before the HCCA works, and for fast starts.

#### 5.5 Settings

Settings are kept in a config file on the SD card (the PC uses the same file in its storage directory, plus command-line options) :

- the segment source : cloud cycle 1-4, or the SD card
- the channel code, and "ask for channel" (the status byte's bit 7)
- the RetroNET store directory
- time zone (for the time segment)

The status line and the menu show the link state : Ethernet up or down, the IP address, and the last network error.

### 6. Phases

Each phase ends with something that can be seen working, on the PC first and then on the board.

1. **Skeleton.** *(Done, 12th December 2026 : both builds start ; the board's log shows `Ethernet : address 192.168.68.68` and the screen shows the network's state ; the PC shows the PC's address.)* Copy the environment and the Makefile from enterprise-plus. Add the Ethernet `net/` module from the test firmware : on the board it starts, and the IP address is logged. The PC build opens an SDL3 window.
2. **CPU, memory, control register.** *(Done, 12th December 2026 : the ROM runs on both builds and passes its checksum ; the LD H,H break is in ; `make z80test` runs the LD H,H check, ZEXDOC and ZEXALL, which all pass. A bug in the copied disassembler, which showed every CB instruction with register E, is fixed.)* The Z80 from enterprise-plus, 64K RAM, the 4K RevA ROM overlay, the control register with the LEDs shown on screen. Test : the ROM runs and its checksum loop finishes (check in the debugger). **LD H,H (64h) is a debug break** : running it stops in the debugger with the PC on the next instruction, so a program can put a breakpoint in its own code. On a real NABU it does nothing (4 cycles). It is added in `source/scripts/z80gen.py`, which makes the Z80's opcode tables, not by editing the tables it makes.
3. **TMS9918A.** *(Done, 12th December 2026 : a new `tms9918` part (Graphics I and II, Multicolour, Text, sprites with the 4-a-line limit, 5S and coincidence, the frame interrupt flag). The ROM shows its NABU logo and then "KEYBOARD FAILURE" and "ADAPTOR FAILURE", as a real NABU does with neither. The LEDs are lamps in the bottom right of the border. On the board it is 41-48% of a core : Z80 15-18%, drawing 24-28%. Graphics II, Multicolour and sprites are first really used by programs, in phase 6. Also found : ESP-IDF 5.5.6 inlines its IRAM clock switch into flash code, which panics at start-up ("Cache error") depending on the image's layout ; `source/components/linker.lf` puts that code in internal RAM.)* Taken from pugputer's V9958 : Graphics I and II, Multicolour, Text, sprites (4 per line, the 5th-sprite flag, collisions), the frame interrupt. Test : the ROM's start screen and its messages appear.
4. **Interrupts and the AY-3-8910.** *(Done, 12th December 2026 : a new `ay8910` part (tones, noise, envelopes, mono out, samples made in step with the emulation into a ring buffer for the sound task) ; the F9318 priority logic, port A mask and port B status, kept up to date with interrupts off, and the IM2 vector. `make aytest` checks the pitch (440Hz) and two envelopes. The board runs at 52-60% of a core. The keyboard byte is checked in phase 5 and IM2 with programs in phase 6.)* The F9318 logic, port A mask and port B status, IM2 vectors. Sound through the siblings' audio output (ES8311 on the board, SDL on the PC). Test : the ROM's polling sees a keyboard byte, and tones play.
5. **Keyboard and joysticks (HLE).** *(Done, 12th December 2026 : `nabu/src/nabu_keyboard.c`, codes from the Technical Manual's Keyboard Encoding Chart (DEL is 7Fh ; `\`, `|`, `` ` `` and `~` are not on the NABU keyboard but are sent as ASCII). CAPS LOCK is kept by the NABU keyboard itself. Bytes go into the 8251A a byte's time (23 lines) apart and wait to be read. A waiting byte is interrupt line 2, which is how the ROM polls it. "KEYBOARD FAILURE" has gone on the PC and the board. The new `-type <text>` (with `-typeat <frame>`) option types for tests : 95h, the typed bytes and the 94h watchdog were checked arriving at the ROM. Only real gamepads are joysticks : hid's WASD stand-in is not used. Found : the debugger shows only 2 machine lines of 17 characters, so they are now control, mask, status, VDP status and the last key byte. Typing a channel code is tested in phase 7, when the ROM gets as far as asking.)* The 8251A (status, data, the mode/command writes it can ignore), 95h at reset, the 94h watchdog, the PC keymap, gamepads as JS1/JS2. Test : the ROM's keyboard test; type a channel code.
6. **Quickload.** *(Done on the PC, 12th December 2026 : `NABUQuickload()` sets things up as MAME's quickload does (5.4). A `quickload.nabu` in the storage (the SD card, or the PC's storage directory) is run at start instead of the ROM, or `-load <file>` on the PC. `-type` gains `\xNN` (any byte) and `\w` (wait half a second). `snake.nabu` runs : title, game and sound. W/A/S/D steer it. (In keyboard mode the first key after SPACE only starts the snake ; it ignores the arrow keys.) This was the first use of IM 2 and of the VDP and keyboard interrupts and their vectors. Snake is in Graphics I (R0 00h, R1 E0h), so Graphics II, Multicolour and sprites still wait for a program that uses them. Still to do : snake on the board (copy it to the SD card as `quickload.nabu`), and with a gamepad.)* `.nabu` straight into RAM. Test : `snake.nabu` from the MAME zip plays with the keyboard and a gamepad.
7. **HCCA and the boot protocol, SD card segments.** *(Done, 12th December 2026 : new parts `hcca` (the TR1863, a byte each way every 320 cycles, two lock-free ring buffers) and `adaptor` (its own task : core 1 on the board, an SDL thread on the PC ; the boot protocol as MAME's adapter.cpp ; packets read one at a time from `nabu/segments/XXXXXX.pak` or `.nabu` on the storage ; CRC ; the time segment). On the PC, with cycle 2's `000001.pak` and `000124.pak` : the ROM loads the NABU Network category menu (with the date and time), the World of Games menu works, and Circus Charlie loads and plays. Found : the menus are all in 000001 ; while a program loads, an advert is shown. With no segment, the ROM shows ADAPTOR FAILURE, PLEASE WAIT, and beeps (its routine at 0692h) once a second as it tries again : the board does the same with an empty SD card. After a 90h (not found), the NABU still sends 10h 06h, which MAME's adaptor ignores too.)* The TR1863 at 111,860 baud, the network task and its ring buffers, the boot protocol, `.pak`/`.nabu` packetizing, CRC, the time segment. Test : the ROM loads 000001 from the SD card and runs it, the same as `mame nabupc -hcca hcca_local -npz`.
   *Added after phase 7 : the control link from c65-emulator (`library/control`, `source/scripts/control.py`) over the board's USB-C port, or the PC's TCP port 6565 with `-control`. It can list, copy (`put` makes the directories), rename and delete files on the storage, type keys (`{go}`, `{yes}`, the arrows ...), show the Z80's registers, peek, poke, reset, pause and resume. It copied cycle 2's 000001 and 000124 to the board's SD card in about a second each, and the board then booted the NABU Network menu from them.*
8. **Cloud segments.** *(Done, 12th December 2026 : `NETHttpGet()` (the board : esp_http_client with the certificate bundle, following redirects ; the PC : libcurl), SNTP on the board once it has an address (UTC until there is a time zone setting). The adaptor looks on the storage first, then downloads the chosen cycle's `XXXXXX.pak` (upper case hex, then lower) into a cache of up to 8MB (PSRAM on the board), dropping the oldest ; segments the cloud does not have are remembered. Cycle 2 by default ; `-cycle <n>` on the PC, the menu in phase 11. On the PC with nothing stored, the menu (000001) came in 555ms and Antarctic Venture (000120) in 571ms. On the board, 000001 came in 1.8s and the menu ran. Found : HTTPS made the firmware bigger than the 1MB app partition, so the board would not start (the build's size check did not see it) : `environment/board/partitions.csv` now gives the app 4MB. Also, the board's log is off while control.py is connected, so what happens then is not logged.)* HTTPS fetches of `cycle N raw/XXXXXX.pak`, the PSRAM cache, SNTP, cycle selection. Test : power on with no PC, choose cycle 2, and the 1984 NABU network comes up from the internet.
9. **Investigate the Internet Adapter (5.3).** *(Done, 12th December 2026 : see `documents/adaptor.md`. The current Internet Adapter takes its catalogue from `cloud.nabu.ca/HomeBrew/titles/filesV3.json` (15 categories, 251 programs, with descriptions, authors and icons : exactly what BAh 00h-1Eh return), news from `News.json`, and a program channel is its `.nabu` file under `HomeBrew/titles/` served as segment 000001. DJ's Playground is `cycle DJ raw`. Found from the open nabunetwork.com adaptor's source and the strings in the current one, which was not run (not allowed in this session). Added : `-adaptor host:port` and `-hccalog <file>` on the PC ; the boot through a test adaptor over TCP matched the built-in one byte for byte. Fixed : after 90h, the NABU's 10h 06h is read. Crypt Raiders' first RetroNET request is BAh 16h (the version).)* Run the real Internet Adapter with MAME, log its HCCA bytes and its HTTP(S) traffic, and write down the results in `documents/adaptor.md`. Add the external-adaptor test option (5.2) here.
10. **RetroNET.** In order : the file store (local, then `http(s)://`), the TCP client, adaptor control (version, time, then channels and news), printer. Test : programs from the NABU homebrew catalogue that use files and TCP behave as they do with the real Internet Adapter (compared through the HCCA log). *(Done, 13th December 2026. The file store (`nabu/store`, files held in memory while open, URLs downloaded), the TCP client (BSD sockets, lwIP on the board ; the adaptor's own server answers "no clients"), adaptor control (catalogue and news from cloud.nabu.ca, the version, date and time), the weather (BAh 20h-22h, from open-meteo.com, as in NABU-LIB's RetroNET-IAControl.h, which is newer than the specification), and the printer (`PRINTER.TXT` in the store). Choosing a program (BAh 1Ah) makes it the channel, served as 000001 : `-channel <name>` does the same from the command line. Checked : DJ's headless menu (categories, news, choosing a cycle, which then loaded), Remote FS Test (to "Done"), RetroNET Chat (connects to cloud.nabu.ca:45817), Weather (on the PC and the board ; the board's HTTP request buffer was made 2K for its long address). Not done : multiplayer (Crypt Raiders sends EFh, which is not published), plugins (F2h), CP/M drives (DEh, DFh answer with a message), NABU News (expects a service on the adaptor's own PC, 127.0.0.1:2323). Not compared byte for byte with the real adaptor, which still has to be set up for TCP.)*
11. **Menu, debugger, settings.** F12 menu : the segment source and cycle, channel prompt, quickload a file, reset, CPU speed, the network status. F10 debugger : from enterprise-plus, always built in, with the NABU's ports and memory map added, and the LD H,H break (phase 2) able to be turned off. Settings are saved to the SD card. *(Done, 13th December 2026. F12 : the channels (cycles 1-4, DJ's Playground, the headless menu for any catalogue program, none), `.nabu` files in `nabu/programs` to load, flat out (F, frames back to back, one in eight drawn, silent), the LD H,H break (B), reset (R). Settings in `NABU.CFG` : channel, weather location (also saved when a NABU program sets it), break. The ROM's own channel-code prompt (status 9Fh) was not added : the headless menu does that job better. The debugger has a third NABU line : the memory map, the last HCCA byte each way, the last segment. Local segments are now per channel, in `nabu/segments/<channel>/`, so choosing a channel is not hidden by another's files ; `nabu/segments/` itself is for the "none" channel. `-menu <frame>` opens the menu for screenshots.)*
12. **Documents.** `usage.md`, `limits.md`, `sources.md`, `adaptor.md`, `library/*.md` (one page per part), in the siblings' style. *(Done, 13th December 2026 : `usage.md`, `limits.md`, `sources.md`, `keyboard.md`, `adaptor.md`, and `library/` pages for nabu, z80, tms9918, ay8910, hcca, adaptor, net and control. The framework parts shared with the siblings (display, usb, hid, keyboard, sound, storage, common) are documented there.)*
13. **Later / optional.** Planned on 13th December 2026 ; the faster HCCA first.

    **13.1 A faster HCCA.** *(Done, 28th December 2026, with no gap, as `quick` in `nabu.cfg` and "Programs load" in the menu. The bytes of cycle 2's start were the same, but it was only 2% sooner : the ROM spends longer than a byte's time on each byte. A program that reads quickly gets them twice as fast. The other programs below weren't tried.)* Today a byte takes 320 Z80 cycles each way (111,860 baud), so cycle 2's 54K menu takes about 5 seconds to arrive, and a large program longer.
    - *How* : in fast mode the next received byte is ready a short gap (HCCA_FAST_CYCLES, to start 32) after the NABU reads the last one, instead of 320 cycles after the last arrived ; and transmit is always empty. A byte is never ready before the last is read, so nothing is lost (no overrun), and both the ROM's polling and RetroNET's interrupt-driven and "Di" (polling with interrupts off) readers get bytes as fast as they take them. The adaptor's task has to keep up : its sends already go into an 8K ring.
    - *The risk* : software that times the HCCA (a loader that counts cycles between bytes, or expects a gap), or an interrupt handler that re-enables interrupts before reading the port. The ROM's time-outs only get longer in the NABU's terms, so they don't matter.
    - *Setting* : `hcca=fast` or `real` in `NABU.CFG`, H in the F12 menu, `-hcca fast` on the command line ; real is the default until it has been tested widely.
    - *Tests* : with `-hccalog`, the bytes each way must be the same as in real mode for : the boot of cycles 1 to 4 and DJ's Playground, a game from each cycle (Circus Charlie, Antarctic Venture), DJ's headless menu (catalogue, news, choosing a channel), Remote FS Test, RetroNET Chat, Weather, snake (quickload, no HCCA). Time the frames from reset to the category menu in both modes (expected : 5 seconds down to under 1). Run them on the board too, where the adaptor's task is on the other core.
    - *If something fails* : look at its HCCA loop in the debugger. Try a larger gap ; if one program still needs real speed, note it in `limits.md` (and the menu's H is there to switch).

    **13.2 Compare with the real Internet Adapter.** Set it up for TCP in its own display, then run each 13.1 test with `-adaptor 127.0.0.1:<port> -hccalog` and with the built-in adaptor, and compare the logs. Fix what differs.

    **13.3 A time zone setting** (`tz=` in `NABU.CFG`, and the menu), so the board's clock, the time segment and the weather's "now" are local, not UTC.

    **13.4 The rest of RetroNET.** *(The server and NHACP done, 28th December 2026.)* The adaptor's own TCP server (D5h-D8h), plugins (F2h : the plugin manager, id 0, at least, so programs find none), NHACP. Multiplayer (EFh) : the NABU side was published in NABU-LIB's `RetroNET-Multiplayer.h` (written down in `documents/adaptor.md`, 13th December 2026). Every sub-command is answered "offline" in its published layout, and the plugin manager finds no plugins *(done, 13th December 2026 : Crypt Raiders shows "CONNECT: OFFLINE" on the PC)*. Then, if wanted, a multiplayer server of this emulator's own so two copies can play each other ; nabu.ca's own server protocol is still not published. Speech (F0h) and the audio recorder (F1h) answer "unsupported" *(done, 13th December 2026)*.

    **13.5 The 8K ROMs** *(can be used, 28th December 2026, but no real one was tried)* (RevB and later) : a setting, `rom=`, once the 4K ROM's behaviour is settled.

Not planned : the floppy disk controller and CP/M (for now, it is network only), the keyboard's processor, the option cards.

### 7. Testing

- The Z80 keeps the enterprise-plus ZEXDOC/ZEXALL runs.
- MAME from the zip, run with the same ROM and the same segment (`-hcca hcca_local -npz`), or connected to the real Internet Adapter (`-hcca null_modem -bitb socket.127.0.0.1:5816`), is the reference : the same screens, and the same bytes on the HCCA.
- An HCCA log option (each byte, with its direction and a time) on both builds makes protocol problems easy to see.
- On the board : the Ethernet/link status first. Check that a missing cable, no DHCP, a failed HTTPS fetch or a refused TCP connection gives a message, not a hang.

### 8. Decisions

| Question | Decision (12th December 2026) |
| --- | --- |
| Where does the Internet Adapter run? | Inside the emulator (section 5). Both builds are stand-alone. |
| Default way onto the network | The built-in Internet Adapter. |
| ROM | The 4K RevA to start with. |
| Floppy disks / CP/M | Not for now : network only. |

Still open :

1. The Internet Adapter's sources for channel lists and news (5.3, phase 9).
2. ~~Which control register bit order is right~~ : the manual's (3.1, checked in phase 2).

---

Written by Paul Robson and Claude, 12th December 2026.
