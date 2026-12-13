# Keyboard and joysticks

How the PC keyboard (a USB keyboard on the board, or the PC's own) and gamepads stand in for the NABU's keyboard and joysticks. The emulator sends what the NABU keyboard would have sent (see `plan.md` 3.3, and `source/library/nabu/src/nabu_keyboard.c`).

## Ordinary keys

Letters, digits, the space and punctuation type as themselves, with SHIFT as usual (US layout). On the NABU, CTRL with a key gives its control code (CTRL+A is 01h).

| PC key | NABU key | Sends |
| --- | --- | --- |
| Enter | GO | 0Dh |
| Backspace | DEL | 7Fh |
| Esc | ESC | 1Bh |
| Tab | TAB (CTRL+I) | 09h |
| Caps Lock | CAPS (locks : letters only) | (nothing itself) |

The NABU keyboard has no `\`, `|`, `` ` `` or `~` keys. Those PC keys still send their ASCII codes, which most NABU programs ignore.

Keys repeat while held, as on the NABU.

## The NABU's special keys

These send one code when pressed and another when released, and do not repeat.

| PC key | NABU key | Pressed | Released |
| --- | --- | --- | --- |
| → | → | E0h | F0h |
| ← | ← | E1h | F1h |
| ↑ | ↑ | E2h | F2h |
| ↓ | ↓ | E3h | F3h |
| Page Down | \|\|\|> (next) | E4h | F4h |
| Page Up | <\|\|\| (previous) | E5h | F5h |
| F2 | NO | E6h | F6h |
| F1 | YES | E7h | F7h |
| F4 | SYM | E8h | F8h |
| Pause | PAUSE | E9h | F9h |
| F3 | TV/NABU | EAh | FAh |

## Joysticks

| Gamepad | NABU | Sends |
| --- | --- | --- |
| Gamepad 1 : D-pad and any button | Joystick 1 : directions and fire | 80h, then 101FURDL |
| Gamepad 2 : D-pad and any button | Joystick 2 : directions and fire | 81h, then 101FURDL |

The second byte is A0h plus fire 10h, up 08h, right 04h, down 02h, left 01h. It is sent again each time it changes. The keyboard does not stand in for a missing gamepad, because typing would move the joystick.

Some programs choose keys of their own instead of the arrows. Snake, for example, steers with W, A, S and D in keyboard mode.

## The emulator's own keys

| Key | What it does |
| --- | --- |
| F10 | Stop the NABU and show the debugger. |
| F12 | The menu : open and close it. |
| CTRL + Alt + AltGr | Restart the board (the board's USB keyboard only). |

F5, F6, F7, F8 and F9 are not NABU keys, so the NABU never sees them. F10 and F12 are kept for the emulator.

### In the menu

| Key | What it does |
| --- | --- |
| Up, Down, Page Up, Page Down | Move. |
| Return | Choose : a channel (the NABU restarts with it, and it is remembered), or load a program. |
| F | Flat out, or the NABU's own speed. |
| B | LD H,H stops in the debugger, or does not. |
| R | Reset the NABU. |
| F12 | Close the menu. |

### In the debugger

| Key | What it does |
| --- | --- |
| F5 | Run (and hide the debugger) |
| F7 | Step one instruction |
| F8 | Step over a CALL, RST, DJNZ or repeating block instruction |
| F9 | Set a breakpoint at the top of the disassembly (again : clear it) |
| F2 | Move the disassembly back to the PC |
| F1 | Reset the NABU |
| 0-9, A-F | Type the disassembly's address ; with SHIFT or CTRL, the memory display's |
| TAB (held) | Show the NABU's screen |

The instruction LD H,H (64h) also stops the Z80 and shows the debugger, as a breakpoint a program can contain.

## Typing from the PC

For tests, the PC build's `-type <text>` option types on the NABU keyboard. `\r` is GO, `\xNN` sends any byte (`\xE2\xF2` presses and releases ↑), and `\w` waits half a second. `-typeat <frame>` says when to start (default : frame 120, two seconds in).

The control script types on the board or the PC : `source/scripts/control.py type '4{go}'`. Keys go in braces : `{go}` `{del}` `{esc}` `{tab}` `{yes}` `{no}` `{sym}` `{pause}` `{tv}` `{next}` `{prev}` `{up}` `{down}` `{left}` `{right}`. `\n` is also GO.
