# Changes

Newest first.

## 28th December 2026 : version 1.2

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.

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
