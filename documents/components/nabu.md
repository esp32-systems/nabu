# NABU

`source/components/nabu`

The machine : memory, ports, interrupts, the keyboard, the display, and running at the right speed. It joins the other parts together.

## Usage

```c
NABUInitialise(rom);                        // Memory, the VDP, sound, the adaptor ; false if no memory
NABUReset();                                // The reset button
bool ran = NABUUpdate();                    // Call it all the time : it runs a frame when one is due
NABUSetSpeed(times);                        // 1-16, or 0 for flat out
NABUQuickload(data,size);                   // A .nabu program into RAM at $140D, and run it
NABUQuickloadFile(name);                    // The same, from the storage
NABUKeyboardType(text);                     // Type (\r GO, \xNN a byte)
NABUPeek(a); NABUPoke(a,d);                 // Memory, as the Z80 sees it
```

## Memory and ports

| Port | |
| --- | --- |
| $00 (write) | Control : bit 0 the ROM off, bits 3-5 the green, red and yellow LEDs |
| $40, $41 | The AY-3-8910 : data, register latch. Register 14 (port A) is the interrupt mask, 15 (port B) the status |
| $80 | The HCCA |
| $90, $91 | The keyboard's 8251 : data, status |
| $A0, $A1 | The TMS9918A |

The 4K ROM is over $0000-$0FFF until the control port's bit 0 is set ; writes always go to RAM.

## Interrupts

The F9318 priority encoder : HCCA receive (0), HCCA transmit empty (1), keyboard (2), VDP (3), then the option cards (4-7, never set). A source counts when its bit is set in the mask (port A, bit 7 for source 0 down to bit 0 for 7). The highest is put on the data bus as its number × 2 for IM 2, and in port B : bit 0 an interrupt is wanted, bits 1-3 its number.

## The keyboard

`nabu_keyboard.c` does what the keyboard's own processor did : the PC's keys become NABU codes (ASCII, the special keys E0h-EAh and their releases at +10h, DEL 7Fh), gamepads become joystick bytes (80h or 81h, then A0h + fire, up, right, down, left), 95h at reset and 94h every 3.7 seconds, sent at the keyboard's speed (6992 baud) from a 64-byte queue. `keyboard.md` has every key.

## The display

`nabu_display.c` draws each TMS9918A line, scaled 4 × 3, with the three LEDs as lamps in the bottom border. A line is only sent to the display when it has changed (a hash of each line is kept).

## Quickload

A `.nabu` file is a program as the ROM would load it from segment 000001 : it goes into RAM at $140D, and runs from $1410 (its first three bytes are a header), with the ROM off, interrupts off, IM 2 and the stack at $FFEE, the end of RAM marked ($A5 $5A at $FFFE) and the AY's ports set up as the ROM leaves them. This follows MAME's quickload.

## Files

| File | |
| --- | --- |
| `include/nabu_module.h` | The interface |
| `src/nabu_machine.c` | Memory, ports, interrupts, the frame, quickload, the debugger's lines |
| `src/nabu_keyboard.c` | The keyboard |
| `src/nabu_display.c` | The picture and the LEDs |
| `src/nabu_run.c` | Frames at the right speed, pausing |
