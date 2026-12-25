# nabu

### NABU PC emulation on the ESP32-P4-PC board

This is an emulator for the NABU Personal Computer (1983), which loaded its programs from a cable television network. That network is now on the internet, at cloud.nabu.ca, and this loads from there : the Internet Adapter is built in. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard and gamepads, SD card, wired Ethernet) and, with the same code, on a PC. Its ROM isn't here : `documents/roms.md` says which it is, and where it goes. `documents/limits.md` says how close it is to the real machine.

| | |
| :-: | --- |
| **The NABU Network** | The four recovered cycles, from 1983 to 1986, and DJ's Playground. |
| **Newer programs** | Any of the 250 or so in cloud.nabu.ca's catalogue, with files, TCP, the weather and news through RetroNET. |
| **Without the internet** | `.nabu` programs, and segments, on the SD card. |
| **The menu (Print Screen)** | The channel, a program to load, the speed, the network and time zone. |
| **The debugger (Scroll Lock)** | The Z80's registers, its code disassembled, and memory. Step, step over, run to a breakpoint, reset. |
| **USB gamepads** | They are joysticks 1 and 2. |

```
make -C source/nabu run         on the PC
make -C source/nabu upload      on the board
```

## Documents

| In `documents/` | |
| --- | --- |
| `install.md` | Putting a ready made version on the board, or on Windows |
| `roms.md` | The ROM it needs, and where it goes |
| `usage.md` | How to build it and use it, the options, channels, the menu, and `control.py` |
| `keyboard.md` | Which key is which, and the joysticks |
| `adaptor.md` | What an Internet Adapter does, and where it gets things |
| `limits.md` | What isn't emulated, or isn't exactly |
| `enhancements.md` | What it has that a real one doesn't |
| `validation.md` | Programs that were tried |
| `todo.md` | What is left to do |
| `components/` | A page for each part |
| `development/` | For working on it. Start with `aistatus.md` |

It is under the MIT licence (`LICENSE`), with some parts by others (`NOTICE`).
