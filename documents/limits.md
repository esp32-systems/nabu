# Limits of the emulation

The aim is an emulation that runs the NABU's software, from the original network's cycles to the programs written for it since, not cycle accuracy. Software that depends on exact timing may not behave as on a real NABU.

## The machine

- **The ROM** : the 4K RevA ROM, or an 8K one (`nabu8k.rom`). No real 8K ROM has been tried, only one made for a test, and there is no floppy disk controller for those that start from a disk.
- **Memory** : 64K of RAM, with the ROM over $0000-$0FFF until bit 0 of the control port is set. ROM can't be written.
- **No** floppy disk controller, so no CP/M from disk ; no option cards (printer, modem, the expansion slots) ; no cassette. The NABU is network only.
- **The control port** ($00) : the ROM switch and the three LEDs (drawn in the display's bottom right corner). The video switch (bit 1) and the printer strobe (bit 2) do nothing ; there is no printer port ($B0).
- **NTSC only** : 60 frames a second, 262 lines of 228 T-states, the Z80 at 3.58MHz.

## The Z80

- Every instruction, including the undocumented ones and flags. It passes ZEXDOC and ZEXALL.
- It runs a line's worth of cycles, then the VDP, sound, keyboard and HCCA catch up. An interrupt is seen at the end of the line it happens in.
- `LD H,H` stops in the debugger (it can be turned off in the menu).

## Interrupts

- The F9318 priority encoder : HCCA receive, HCCA transmit, keyboard, VDP, then the four option card lines, which are never set. The vector is the source's number times two, for interrupt mode 2.
- The mask is the AY-3-8910's port A ; the status is its port B.

## The video (TMS9918A)

- Graphics I, Graphics II, Multicolour and Text, with sprites (four on a line, the fifth sprite and coincidence flags).
- **When the emulator is late**, it doesn't draw every frame. The sprites' flags are still worked out on those, so collisions aren't missed.
- **A line at a time** : a change part of the way across a line shows from the next one.
- VRAM access is never too fast : programs that write faster than a real TMS9918A allows still work here.
- The F18A (80 columns), which some newer programs need, is not emulated : they start, but their 80-column screens don't show.
- The picture, with its border (320 x 240), is scaled 4 x 3 to the 1280 x 720 display.

## Sound (AY-3-8910)

- Three tone channels, noise and the envelope, at the chip's clock (1.79MHz), averaged down to the output rate. Mono.
- The output has no DC filtering.
- In turbo, it is silent.

## The keyboard

- Its function, not its processor : key codes, the special keys (with their release codes), joysticks, and the reset and watchdog codes, as the real keyboard sends them, at its speed.
- The PC keyboard is the NABU's by meaning, not position : what is typed is what the NABU gets. `documents/keyboard.md` has every key.
- Joysticks come only from USB gamepads : the keyboard does not stand in for one, as the arrow keys are NABU keys.

## The HCCA and the adaptor

- The HCCA runs at its real speed (111,860 baud, a byte every 320 Z80 cycles), unless "Programs load" is "Quickly". That was tried with cycle 2's start only : the bytes were the same. A program that counts the time between bytes may not like it.
- The built-in Internet Adapter does the network adaptor's boot protocol and RetroNET (`documents/adaptor.md`) : the file store, the TCP client, the catalogue, news, weather, the date and time, and choosing a channel. It also has NHACP 0.1 and the adaptor's own TCP server. **Not done** : multiplayer games (EFh is answered "offline", so Crypt Raiders and the Multiplayer category say they cannot connect ; nabu.ca's server protocol is not published), plugins (F2h : none are found), speech and the audio recorder (F0h, F1h : answered "unsupported", as there is no microphone), CP/M drives (DEh answers with a message), a real ping (EDh always says that there was no reply), the remote shell (EEh is always refused), and programs that expect a service on the adaptor's own PC (NABU News, at 127.0.0.1:2323 ; RSHELL).
- The version reported is that of the real adaptor whose behaviour this follows (`2026.12.07.00`) ; a newer adaptor is never said to be there.
- The file store holds open files in memory, so very large files (several megabytes) may not open on the board. File times are always the present time.
- The weather's icons are this emulator's own drawings, not the real adaptor's.
- The built-in adaptor has not yet been compared byte for byte with the real one, which has to be set up for TCP first (`-adaptor`, `-hccalog`).

## The network

- On the board : wired Ethernet with DHCP only (no Wi-Fi, no fixed address). The time comes from pool.ntp.org, and the menu has the time zone. The PC uses its own.
- Without the internet, only segments on the storage can be loaded.

## Turbo

Frames run back to back. Only as many are drawn as can be seen, and there is no sound. The HCCA keeps its speed in the NABU's time, so loading is faster too, as far as the adaptor keeps up. The board hasn't been measured since 25th December 2026 : it was about half busy at the NABU's own speed.
