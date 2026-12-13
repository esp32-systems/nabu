// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_module.h
//      Purpose :   The NABU PC : how the application runs it.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define NABU_CPU_HZ         (3579545)                                               // 10.738635MHz / 3
#define NABU_LINES          (262)                                                   // A TMS9918A frame (NTSC)
#define NABU_LINE_CYCLES    (228)                                                   // Z80 T-states a line (227.5)

//
//      The three front panel LEDs (bits of NABUGetLEDs()).
//
#define NABU_LED_CHECK      (0x01)                                                  // Green
#define NABU_LED_ALERT      (0x02)                                                  // Red
#define NABU_LED_PAUSE      (0x04)                                                  // Yellow

bool NABUInitialise(void);                                                          // Set up ; false if no memory.
void NABUReset(void);                                                               // The reset button (and power on).
void NABURunFrame(void);                                                            // Run one frame (a 60th of a second).
uint32_t NABUFrameMicroseconds(void);                                               // How long a frame is.
uint8_t NABUGetLEDs(void);                                                          // Which LEDs are lit.
void NABUPoke(uint16_t address,uint8_t data);                                       // Write memory (RAM).
uint8_t NABUPeek(uint16_t address);                                                 // Memory as the Z80 sees it.
uint8_t NABUGetControl(void);                                                       // The control register (port $00).
bool NABUQuickload(const uint8_t *data,uint32_t size);                              // A .nabu file into RAM, and run it.
void NABUKeyboardSend(const uint8_t *bytes,int count);                              // Bytes from the keyboard.
bool NABUKeyboardBusy(void);                                                        // Some not yet sent.
bool NABUMenuOpen(void);                                                            // (F12 does.)
bool NABUMenuUpdate(void);                                                          // F12 menu : true if open (don't run)
bool NABUIsFast(void);                                                              // Flat out (the menu's F)
bool NABUQuickloadFile(const char *name);                                           // Load a .nabu from the storage, run it
void NABUSettingsInitialise(void);                                                  // NABU.CFG
void NABULoadSettings(void);
void NABUSaveSettings(void);
void NABUSettingsChannelGiven(void);                                                // -channel/-cycle : not the file's
void NABUSkipDrawing(bool skip);
void NABUKeyboardType(const char *text);                                            // Type text (\r : GO, \xNN a byte)

extern uint64_t nabuTimeCPU,nabuTimeOther;                                          // Microseconds spent (for the log).

//
//      The ROMs, built in by the application (scripts/bin2c.py).
//
extern const uint8_t nabuRom[];
extern const uint32_t nabuRom_size;
