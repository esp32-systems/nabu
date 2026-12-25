// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tms9918_module.h
//      Purpose :   TMS9918A Video Display Processor
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define TMS_VRAM_SIZE       (0x4000)                                                // 16K of video RAM
#define TMS_ACTIVE_LINES    (192)                                                   // Lines of picture
#define TMS_LINE_PIXELS     (320)                                                   // A line drawn : 32 border,
#define TMS_BORDER          (32)                                                    // 256 picture, 32 border.
#define TMS_DISPLAY_LINES   (240)                                                   // Lines drawn : 24 border, 192
#define TMS_TOP_BORDER      (24)                                                    // picture, 24 border.

void TMSInitialise(void);                                                           // Allocate the VRAM, and reset.
void TMSReset(void);                                                                // Registers and status cleared.
void TMSWrite(int port,uint8_t data);                                               // Port 0 data, port 1 control.
uint8_t TMSRead(int port);                                                          // Port 0 data, port 1 status.
bool TMSInterrupt(void);                                                            // The INT line (true = asserted).
void TMSEndOfPicture(void);                                                         // The last picture line has gone : F is set.
//
//      Draws display line 'row' (0-239 : 24 lines of top border, the 192 of the picture,
//      24 of bottom border) as 320 colour numbers, 0-15 (0 is shown as the backdrop). A
//      picture line also checks the sprites, setting the 5th sprite and coincidence flags.
//
void TMSDrawLine(int row,uint8_t *pixels);
void TMSSkipLine(int row);                                                          // Don't, but do its sprites' flags
//
//      The colours, as $RRGGBB.
//
uint32_t TMSGetColour(int colour);
//
//      For the debugger.
//
uint8_t TMSGetRegister(int reg);
uint8_t TMSGetStatus(void);
uint16_t TMSGetAddress(void);
uint8_t TMSPeekVRAM(uint16_t address);
