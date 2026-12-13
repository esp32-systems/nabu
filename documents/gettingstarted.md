# Getting Started

This emulates the NABU Personal Computer, a 1983 Z80 computer that loaded all its software from a cable TV network. It starts the NABU's 4K ROM, which asks the network for its software, and an Internet Adapter built into the emulator answers from the internet : the original NABU Network's cycles, and the hundreds of programs written since, from cloud.nabu.ca.

There are two ways to run it, and they behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard, an SD card and a wired Ethernet connection. USB gamepads (the joysticks) are optional.
- **The PC** : the same emulator in an SDL3 window, on Linux.

Both need the internet, unless the software they load is on the storage (see "Without the internet").

## What you need

- The source, and the tools to build it : CMake, a C compiler, SDL3 and libcurl for the PC ; PlatformIO for the board. The makefiles are in `source/environment`.
- Python 3 (`bin2c.py` turns the ROM into C).
- The ROM, in `documents/roms` : `nabupc-u53-90020060-reva-2732.bin`, the 4K RevA ROM. It is built into the emulator.

## Running it on the PC

In `source/apps/nabu` :

```
make run
```

This builds it and opens a window. The ROM starts, the NABU's lights flash, and after a few seconds the NABU Network's category menu appears : press a number and GO (Return). `4` then `3`, for example, is World of Games, then Circus Charlie.

Options go after `ARGS=`, in quotes : `make run ARGS="-channel WEATHER.NABU"`. The built program is `build/nabu` (at the top level), and `make run` runs it in `source/runtime/storage`, which is its storage (the SD card).

| Option | Does |
| --- | --- |
| `-channel <name>` | The channel : `cycle 1 raw` to `cycle 4 raw`, `cycle DJ raw`, or a program in the cloud.nabu.ca catalogue, by its file name (`WEATHER.NABU`, `CRYPTRAIDERS.NABU`) |
| `-cycle <n>` | Cycle 1 to 4 (0 : none) : the same as `-channel "cycle n raw"` |
| `-load <file>` | Load a `.nabu` program into memory and run it, instead of the ROM's start |
| `-type <text>` | Type this on the NABU's keyboard. `\r` is GO, `\xNN` any byte, `\w` waits half a second |
| `-typeat <n>` | Start typing at frame n (the default is 120, two seconds) |
| `-adaptor <host:port>` | Use a real Internet Adapter (or nabud) listening there, instead of the built-in one |
| `-hccalog <file>` | Log every byte between the NABU and the adaptor |
| `-control` | Listen for `control.py -r` on TCP port 6565 (see "The control link") |
| `-debug` | Start in the debugger, stopped |
| `-headless` | No window or sound (for testing) |
| `-frames <n>` | Stop after n frames (a 60th of a second each) |
| `-screenshot <file>` | With `-frames` : save the display as a `.bmp` before stopping |
| `-menu <frame>` | Open the menu at that frame (for screenshots of it) |
| `-storage <dir>` | The storage directory, instead of the current one |

`build/nabu --help` lists them. `make emulator` builds it without running it, and it can be run from anywhere : its storage is the current directory, or the one `-storage` gives.

```
make run ARGS="-channel 'DJ HEADLESS 2024.04.02.NABU'"
build/nabu -storage source/runtime/storage -load /home/me/snake.nabu
build/nabu -headless -frames 2000 -screenshot menu.bmp
```

## Running it on the board

1. Put a FAT-formatted SD card in the board. It can be empty : the emulator makes the directories it needs.
2. Plug the board into a network with DHCP and a way to the internet.
3. Connect the board's USB-C port to the PC, and in `source/apps/nabu` :

    ```
    make upload
    ```

   This builds it, writes it to the board and restarts the board. `make serial` then shows its log, which includes the network's address and each segment the NABU asks for. `make compile` only builds it.

The ROM starts at once, but the first segment can only come once the network is up, so the first menu takes a few seconds longer than on the PC.

## Channels

The NABU loads segment 000001 at start, which is the channel's first program. A channel is :

- **A cycle** : the original NABU Network, as broadcast. Cycle 2 ('84 v2) is the default ; cycles 1, 3 and 4, and DJ's Playground, are the others. Each segment is downloaded the first time it is wanted (about half a second), and then kept in memory.
- **A program** : any program in the cloud.nabu.ca catalogue, which has 250 or so : games, demos, utilities, ports from the MSX and ColecoVision, and programs that use the internet (chat, weather, IRC, Cloud CP/M).

To choose a channel, use the menu (F12). To get back, press F12 and choose another channel.

The channel is remembered in `NABU.CFG` on the storage. It can also be set there by hand, with the SD card in a PC : `channel=Frenzy! (1982-83).nabu`.

### The headless menu : the RetroNET programs

The cycles are the 1980s network, so they have none of the programs written since. To reach those, on the PC or the board :

1. Press F12, choose **"Headless menu : every program in the catalogue"** and press Return. The NABU restarts into DJ Sures' headless menu (the channel `DJ HEADLESS 2024.04.02.NABU`).
2. Choose a category (Coleco Ports, Games, Multiplayer, Utilities ...), then a program. It shows the program's description and author ; choose it, and it becomes the channel and the NABU restarts into it.
3. To choose another, press F12 and choose the headless menu again.

A program on nabu.ca's site (`https://nabu.ca/software/<number>`) is found under the category its page gives. Its file name, on the page's Download link, is the channel name, for `-channel` on the PC or `channel=` in `NABU.CFG`.

The menu asks the built-in Internet Adapter for the catalogue and news, which come from cloud.nabu.ca, so the network must be up. Programs in the Multiplayer category start, but say they cannot connect (`documents/limits.md`).

## The menu (F12)

F12 opens the menu over the display, and the NABU stops until it is closed.

| Key | |
| --- | --- |
| Up, Down, Page Up, Page Down | Move |
| Return | Choose : a channel (the NABU restarts with it), or load a program |
| F | Flat out, or the NABU's own speed |
| B | The LD H,H debug break : on or off |
| R | Reset the NABU |
| F12 | Close |

It also shows the channel, the network's state and address, and the weather's location. Below the channels it lists the `.nabu` files in `nabu/programs` on the storage : choosing one loads it and runs it.

## The storage

| Where | What |
| --- | --- |
| `NABU.CFG` | The settings : the channel, the weather's location, the debug break |
| `quickload.nabu` | If it is there when the emulator starts, it is loaded and run instead of the ROM's start |
| `nabu/programs/` | `.nabu` programs for the menu to load |
| `nabu/store/` | The files that NABU programs keep through RetroNET (`PRINTER.TXT` holds what is printed) |
| `nabu/segments/<channel>/` | Segments for a channel, used before the internet's : `XXXXXX.pak` (as cloud.nabu.ca has them) or `XXXXXX.nabu` |
| `nabu/segments/` | Segments for the "None" channel |

### Without the internet

Put a cycle's `.pak` files in `nabu/segments/cycle 2 raw/` (or the channel you use), and they are used instead of the internet's. With the "None" channel, only the files in `nabu/segments/` are used.

## The keyboard and joysticks

The PC keyboard is the NABU's keyboard. Return is GO ; the arrow keys, Page Up and Page Down (PREV, NEXT), F1 to F4 (NO, YES, SYM, TV) and Pause are the NABU's special keys. USB gamepads are joysticks 1 and 2. `documents/keyboard.md` has every key.

## The debugger (F10)

F10 stops the Z80 and shows the debugger : the code around PC, the registers, memory, and three lines for the NABU : the control port, the interrupt mask and status, the VDP's status, the last key code, the memory map (whether the ROM is in), the last byte each way on the HCCA, and the last segment asked for.

| Key | |
| --- | --- |
| F5 | Run (until F10 or a breakpoint) |
| F7 | Step one instruction |
| F8 | Step over |
| F9 | Set a breakpoint at the code address |
| F2 | Code address back to PC |
| F1 | Reset |
| 0–9, A–F | Type a code address ; with SHIFT or CTRL, the memory address |
| TAB (held) | Show the NABU's display |

`LD H,H` (byte $64), which does nothing on a Z80, stops in the debugger too, so a program can be stopped where it is wanted. The menu's B turns this off, for software that uses it.

## The control link

`source/scripts/control.py` works the emulator from the PC : over the board's USB serial port (`/dev/ttyACM0`), or the PC version's TCP port with `-r` (run it with `-control`).

```
control.py ls nabu                      list a directory
control.py put snake.nabu nabu/programs/snake.nabu
control.py get NABU.CFG                 copy a file back
control.py rm quickload.nabu
control.py type '4{go}'                 type on the NABU's keyboard
control.py regs                         the Z80's registers
control.py reset
```

`control.py` without arguments lists everything it does.

## A real Internet Adapter

`-adaptor host:port` (the PC only) sends the NABU's bytes to a real Internet Adapter, or nabud, set up to listen on TCP (port 5816 is usual), instead of the built-in one. With `-hccalog` the two can be compared byte for byte.
