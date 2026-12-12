# nabu

### NABU PC Emulation on the ESP32-P4-PC board

An emulator of the NABU Personal Computer (1983), which loads its programs from the NABU network : now on the internet. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard and gamepads, SD card, wired Ethernet) and, with the same code, on a PC in an SDL3 window. Both are stand-alone : the network adaptor is built in.

**Work in progress** : `documents/plan.md` is the plan, and says which phase it has reached.

## Building

- `make` builds the board firmware ; in `source/apps/nabu`, `make upload` writes it to the board over the USB-C port and `make serial` shows its log.
- `make emulators` builds the PC version, into `build/nabu` ; `build/nabu --help` lists its options.

The board is set up as in the sibling projects (PlatformIO, pioarduino's espressif32 55.03.313, ESP-IDF 5.5). The PC version needs SDL3 and CMake.
