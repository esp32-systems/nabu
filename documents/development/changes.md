# Changes

Newest first.

## 1st January 2027 : version 1.5

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.4

- **On the SD card, everything but the ROMs is in `/software/nabu`**, which was `/nabu`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/nabu`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- `control.py`'s `channel` takes the channel's name again.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.3

- **On the SD card, the ROMs go in `/systems/roms/nabu`**, which were in `/roms/nabu`. **Everything else is in `/nabu`**. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/nabu`**, if it is there and nothing has been chosen yet, and not at the top of the card. `quickload.nabu` is looked for there too.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns. The last bytes on the HCCA and the last segment are no longer shown.
- **Writing one of the video chip's registers moves its memory address too**, as the real one has one place for both.
- **In the bitmap mode, the video chip's register 3 masks the patterns as well as the colours**, as in the real one.
- **An 8K ROM can be used**, if there is a `nabu8k.rom` beside the 4K one. "ROM" in the menu chooses, from the next reset, and so does `-rom 8`. It hasn't been tried with a real one.
- **Programs can load quickly** : "Programs load" in the menu, or `-quick 1`. A byte is then ready as soon as the one before has been read. It helps programs that read faster than the link's 111,860 baud (8K took 0.37 seconds, not 0.79), but the start of cycle 2 is only 2% sooner, as the ROM itself takes longer than that over each byte.
- **The Internet Adapter has NHACP** (version 0.1), with files, directories, web pages and the date.
- **It has its server**, so that others can connect to the NABU by TCP : "Server" in the menu, or `-server <port>`. It is off until then.
- **It has directories, a file's size can be changed, and it gives a name's address and the room on the disk.**
- **A download that fails is tried three times** before the adaptor says that the segment doesn't exist.
- **A byte that the NABU sends isn't lost if the adaptor is busy** : the link says that it isn't ready.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.2

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `load <file>`, for one on the storage, is `start`, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.

## 26th December 2026 : version 1.1

- **The board's green LED flashes while something loads.**
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026 : Windows has the network

- **`http://` and `https://` work on Windows**, through its own WinHTTP (`source/runtime/source/network/http.c`). Its version had no way to fetch a cycle, as there is no libcurl in it.

## 25th December 2026 : the reference design

It now follows `common/reference.md`. No program's picture, memory or sound changed (`../validation.md`).

- **The ROM is a file**, in `/roms/nabu` on the SD card, and no longer built in or committed (`../roms.md`).
- **Layout** : `source/nabu` is the application, `source/components` the library, and `disks/` the PC's storage.
- **The shared parts** (common, display, USB, HID, keyboard, sound, storage, ROMs, network, the build and the runtime) are the X16's. The network follows redirections, which the X16's doesn't.
- **The Z80** and its debugger are the Aquarius+'s, which reads its code through pointers. `Z80_LDHH()` was added to it, for the LD H,H break.
- **Keys** : Print Screen is the menu (F12 still is too), and Scroll Lock the debugger, which was F10. Ctrl-F12 is turbo, and Ctrl-Escape resets. Escape is the NABU's ESC, and no longer closes the window.
- **The menu** is the same as the other systems'. It has the network and time zone, which are new.
- **The settings** are in `nabu.cfg`, in a new form, and in `/nabu` on the SD card. An old `NABU.CFG` isn't read, so choose the channel again.
- **Options** : `-speed`, `-dump` and `-wav` are new. `-screenshot` is a PPM file, not a BMP, and doesn't need `-frames`. `-menu` has gone, as `control.py` does that.
- **`control.py`** : `load`, `channel`, `roms`, `run`, `status`, `speed`, `bench`, `cores`, `key`, `menu` and `shot` are new.
- **Speed** : a frame that is late is run but not drawn. Its sprites are still checked, or a game could miss a collision.

## 12th and 13th December 2026

It was written. `plans.md` has each phase.
