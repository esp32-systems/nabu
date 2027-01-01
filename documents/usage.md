# Using the NABU emulator

This emulates the NABU Personal Computer, a 1983 Z80 computer that loaded all its software from a cable TV network. It starts the NABU's 4K ROM, which asks the network for its software, and an Internet Adapter built into the emulator answers from the internet : the original NABU Network's cycles, and the hundreds of programs written since, from cloud.nabu.ca.

There are two ways to run it, and they behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard, an SD card and a wired Ethernet connection. USB gamepads (the joysticks) are optional.
- **The PC** : the same emulator in an SDL3 window, on Linux or Windows.

Both need the internet, unless the software they load is on the storage (see "Without the internet").

## What you need

- The source, and the tools to build it : CMake, a C compiler, SDL3 and libcurl for the PC (Windows has its own) ; PlatformIO for the board. The makefiles are in `source/environment`.
- The 4K ROM. `roms.md` says which it is, and where it goes. It isn't included.

`install.md` has how to install a ready made version instead.

## Running it on the PC

In `source/nabu` :

```
make run
```

This builds it and opens a window. The ROM starts, the NABU's lights flash, and after a few seconds the NABU Network's category menu appears : press a number and GO (Return). `4` then `3`, for example, is World of Games, then Circus Charlie.

Options go after `ARGS=`, in quotes : `make run ARGS="-channel WEATHER.NABU"`. The built program is `build/nabu` (at the top level), and `make run` uses `disks/` as its storage (the SD card).

| Option | Does |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-channel <name>` | The channel : `cycle 1 raw` to `cycle 4 raw`, `cycle DJ raw`, or a program in the cloud.nabu.ca catalogue, by its file name (`WEATHER.NABU`, `CRYPTRAIDERS.NABU`) |
| `-cycle <n>` | Cycle 1 to 4 (0 : none) : the same as `-channel "cycle n raw"` |
| `-load <file>` | Load a `.nabu` program into memory and run it, instead of the ROM's start |
| `-type <text>` | Type this on the NABU's keyboard. `\r` is GO, `\xNN` any byte, `\w` waits half a second |
| `-typeat <n>` | Start typing at frame n (the default is 120, two seconds) |
| `-adaptor <host:port>` | Use a real Internet Adapter (or nabud) listening there, instead of the built-in one |
| `-hccalog <file>` | Log every byte between the NABU and the adaptor |
| `-quick <0 or 1>` | Whether programs load as fast as the NABU can take them |
| `-server <port>` | Let others connect to the NABU by TCP, at this port. 0 is off |
| `-rom <4 or 8>` | Which ROM : 8 is `nabu8k.rom` |
| `-speed <n>` | Run at n times the speed, 1 to 16. 0 or `max` is as fast as it will go |
| `-control [port]` | Listen for `control.py` on TCP port 6565, or another |
| `-debug` | Start in the debugger, stopped |
| `-headless` | No window or sound (for testing) |
| `-frames <n>` | Close after n frames (a 60th of a second each) |
| `-screenshot <file>` | Save the display, as a PPM file, when it closes |
| `-dump <file>` | Save the 64K that the Z80 sees, when it closes |
| `-wav <file>` | Record the sound, and don't play it |
| `-storage <dir>` | The storage directory, instead of the current one |

`build/nabu --help` lists them. `make emulator` builds it without running it, and it can be run from anywhere : its storage is the current directory, or the one `-storage` gives.

```
make run ARGS="-channel 'DJ HEADLESS 2024.04.02.NABU'"
build/nabu -storage disks -load nabu/programs/snake.nabu
build/nabu -headless -frames 2000 -screenshot menu.ppm
```

## Running it on the board

1. Put a FAT-formatted SD card in the board, with the ROM on it (`roms.md`). The emulator makes the other directories it needs.
2. Plug the board into a network with DHCP and a way to the internet.
3. Connect the board's USB-C port to the PC, and in `source/nabu` :

    ```
    make upload
    ```

   This builds it, writes it to the board and restarts the board. `make serial` then shows its log, which includes the network's address and each segment the NABU asks for. `make compile` only builds it.

The ROM starts at once, but the first segment can only come once the network is up, so the first menu takes a few seconds longer than on the PC.

## Channels

The NABU loads segment 000001 at start, which is the channel's first program. A channel is :

- **A cycle** : the original NABU Network, as broadcast. Cycle 2 ('84 v2) is the default ; cycles 1, 3 and 4, and DJ's Playground, are the others. Each segment is downloaded the first time it is wanted (about half a second), and then kept in memory.
- **A program** : any program in the cloud.nabu.ca catalogue, which has 250 or so : games, demos, utilities, ports from the MSX and ColecoVision, and programs that use the internet (chat, weather, IRC, Cloud CP/M).

To choose a channel, use the menu (Ctrl-F11). To get back, open it again and choose another channel.

The channel is remembered. It can also be set from the PC : `control.py channel "Frenzy! (1982-83).nabu"`.

### The headless menu : the RetroNET programs

The cycles are the 1980s network, so they have none of the programs written since. To reach those, on the PC or the board :

1. Press Ctrl-F11, choose Channel, then **"Any program (the headless menu)"**, and press Return. The NABU restarts into DJ Sures' headless menu (the channel `DJ HEADLESS 2024.04.02.NABU`).
2. Choose a category (Coleco Ports, Games, Multiplayer, Utilities ...), then a program. It shows the program's description and author ; choose it, and it becomes the channel and the NABU restarts into it.
3. To choose another, open the menu and choose the headless menu again.

A program on nabu.ca's site (`https://nabu.ca/software/<number>`) is found under the category its page gives. Its file name, on the page's Download link, is the channel name, for `-channel` or `control.py channel`.

The menu asks the built-in Internet Adapter for the catalogue and news, which come from cloud.nabu.ca, so the network must be up. Programs in the Multiplayer category start, but say they cannot connect (`documents/limits.md`).

## Keys

| Key | Does |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger : stop, and run again |
| Ctrl-F12 | Turbo : as fast as it will go, and back to normal |
| Ctrl-Escape | Reset |

## The menu

Ctrl-F11 opens it over the display, and the NABU stops until it is closed. Up and Down choose, Left and Right change, Return does it, and Ctrl-F11 or Escape closes it. In a list Page Up and Page Down move faster, and Escape goes back.

| Item | |
| --- | --- |
| Reset | What the NABU's reset button does |
| Channel | Choose one : cycles 1 to 4, DJ's Playground, the headless menu, or none. The NABU restarts with it |
| Load a program | Choose a `.nabu` file on the storage. It is loaded, and runs |
| Speed | Normal, 2, 4 or 8 times, or Turbo |
| Programs load | "As it was" is at the real speed of the link to the adaptor. "Quickly" has each byte ready as soon as the NABU has read the last. It helps some programs a lot, but the ROM hardly at all |
| ROM | 4K, or 8K if there is a `nabu8k.rom`. It changes at the next reset |
| Network | On or off, and its address, or why it hasn't one |
| Server | Off, or port 5001 : others can connect to the NABU by it, if the program that is running uses the adaptor's server. Anyone on your network can, so leave it off otherwise |
| Time zone | For the NABU's clock, and the weather. On the PC it is the PC's |
| Weather | The place it is for. The NABU's weather program sets it |
| Stop at LD H,H | Whether that instruction stops in the debugger |

All but the first and third are kept, in `nabu.cfg` (on the SD card, in `/software/nabu`).

## The storage

| Where | What |
| --- | --- |
| `systems/roms/nabu/` | The ROM. (Beside the program on the PC, `roms/nabu/`) |
| `nabu.cfg`, on the SD card in `nabu/` | The settings |
| `quickload.nabu`, on the SD card in `nabu/` | If it is there when the emulator starts, it is loaded and run instead of the ROM's start |
| `nabu/programs/` | `.nabu` programs. The menu's list starts here |
| `software/nabu/store/` | The files that NABU programs keep through RetroNET (`PRINTER.TXT` holds what is printed) |
| `software/nabu/segments/<channel>/` | Segments for a channel, used before the internet's : `XXXXXX.pak` (as cloud.nabu.ca has them) or `XXXXXX.nabu` |
| `software/nabu/segments/` | Segments for the "None" channel |

### Without the internet

Put a cycle's `.pak` files in `software/nabu/segments/cycle 2 raw/` (or the channel you use), and they are used instead of the internet's. With the "None" channel, only the files in `software/nabu/segments/` are used.

## The keyboard and joysticks

The PC keyboard is the NABU's keyboard. Return is GO ; the arrow keys, Page Up and Page Down (PREV, NEXT), F1 to F4 (NO, YES, SYM, TV) and Pause are the NABU's special keys. USB gamepads are joysticks 1 and 2. `documents/keyboard.md` has every key.

## The debugger

Scroll Lock stops the Z80 and shows the debugger : the code around PC, the registers, memory, and for the NABU the control port (CTL), the interrupt mask (MSK) and status (ST), the VDP's status (VD), the last key code (KY), and whether the ROM or RAM is at 0000. CY is the cycles since the frame began.

| Key | |
| --- | --- |
| F5, Escape, Scroll Lock | Run (until Scroll Lock or a breakpoint) |
| F7 | Step one instruction |
| F8 | Step over |
| F9 | Set a breakpoint at the code address |
| F2 | Code address back to PC |
| F1 | Reset |
| 0–9, A–F | Type a code address ; with SHIFT or CTRL, the memory address |
| Up, Down | The memory, a screenful back or on |
| TAB (held) | Show the NABU's display |

`LD H,H` (byte $64), which does nothing on a Z80, stops in the debugger too, so a program can be stopped where it is wanted. The menu's "Stop at LD H,H" turns this off, for software that uses it.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py try snake.nabu   copy a program to the SD card, and run it
control.py type '4{go}'     type
control.py shot             save the display, as shot.png
```

## A real Internet Adapter

`-adaptor host:port` (the PC only) sends the NABU's bytes to a real Internet Adapter, or nabud, set up to listen on TCP (port 5816 is usual), instead of the built-in one. With `-hccalog` the two can be compared byte for byte.

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
