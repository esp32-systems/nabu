# Control

`source/library/control`

The control link, from the c65-emulator project : a program on the PC (`source/scripts/control.py`) works the emulator, over the board's USB serial port, or the PC version's TCP port 6565 (`-control`).

## Usage

```c
CTLUpdate();                                // In the main loop : do any commands that have come
bool p = CTLIsPaused();                     // PAUSE : the NABU should not run
```

## Commands

A command is a line of text : a word, then its arguments, separated by spaces. Numbers, names and data are all in hex, so nothing needs quoting. The reply is a line : `OK`, perhaps with an answer, or `ERR` and a message. While the link is in use (from `HELLO` to `BYE`, or 10 seconds of silence), the board's log is turned off, as it shares the port.

| Command | |
| --- | --- |
| `HELLO`, `BYE` | Start and end : `OK NABUCONTROL 1` |
| `STATUS` | Paused, typing |
| `DIR`, `READ`, `WRITE`, `CREATE`, `DELETE`, `RENAME`, `MKDIR` | Files on the storage |
| `TYPE` | Type on the NABU's keyboard |
| `REGS`, `PEEK`, `POKE` | The Z80's registers and memory |
| `RESET`, `PAUSE`, `RESUME` | The NABU |

`control.py` turns these into `ls`, `get`, `put`, `rm`, `mv`, `mkdir`, `type`, `regs`, `peek`, `poke`, `reset`, `pause` and `resume` (`gettingstarted.md`).

## Files

| File | |
| --- | --- |
| `include/control_module.h` | The interface |
| `src/control.c` | The commands |
