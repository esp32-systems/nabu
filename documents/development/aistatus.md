# AI status

**Version 1.1 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Read this first. It is for whoever picks the project up.

## What it is

An emulator of the NABU PC, a Z80 home computer of 1983 that loaded its programs from a cable network, for the Olimex ESP32-P4-PC and for the PC with SDL3. Its Internet Adapter is built in, and gets the programs from cloud.nabu.ca. It works : the original network's cycles and the newer programs tried all run. It isn't cycle exact (`../limits.md`).

It follows the reference design, `/aux/systems/common/reference.md`.

## Where things are

| | |
| --- | --- |
| `source/nabu` | The application : options, the ROM, keys, menu, settings |
| `source/components/nabu` | The machine : `_machine` (memory, ports, interrupts, a frame, loading), `_run` (frames at the right speed), `_keyboard`, `_display` |
| `source/components/adaptor` | The Internet Adapter, in a task of its own. `../adaptor.md` is what a real one does |
| `source/components/hcca` | The serial link between the two |
| `source/shared/parts/tms9918`, `ay8910` | The video and the sound |
| `source/shared/parts/z80` | The Aquarius+'s, with the LD H,H break |
| The other components | The X16's |
| `documents/reference` | The ROM, not committed |

## Working rules

- **The board is shared.** Use it only when the owner says so for that time. `make compile` is always all right.
- Build for the PC and the board, and run `tests.md`, before each commit.
- **Commit at the end of each stage, and push it.** It is https://github.com/esp32-systems/nabu. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- Change a document in the same commit as what it describes. Take things out of `todo.md` when they are done.

## Known traps

- The macros given to `z80_execute.h` are used inside its functions, so their names can clash with its own variables. `Z80_ACKNOWLEDGE()` can't use anything called `vector`.
- Code is read through `codePages[]`, which `_SetControl()` sets for the ROM.
- A line that isn't drawn must still have its sprites checked (`TMSSkipLine()`).
- Flat out, the NABU gives up waiting before the internet answers. Test the network at normal speed.
