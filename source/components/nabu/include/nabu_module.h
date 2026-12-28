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

bool NABUInitialise(const uint8_t *rom);                                            // Set up ; false if no memory. The ROM must stay
#define NABU_ROM_SIZE       (0x1000)                                                // where it is
#define NABU_LARGE_ROM_SIZE (0x2000)                                                // The later ones'
void NABUGiveLargeROM(const uint8_t *rom);                                          // One of those, or NULL. It must stay too
bool NABUHasLargeROM(void);
void NABUSetLargeROM(int on);                                                       // Use it, from the next reset
int NABUGetLargeROM(void);
void NABUReset(void);                                                               // The reset button (and power on).
void NABURunFrame(bool draw);                                                       // Run one frame (a 60th of a second).
uint32_t NABUGetFrameCount(void);                                                   // Frames run since it started
uint32_t NABUFrameMicroseconds(void);                                               // How long a frame is.
uint8_t NABUGetLEDs(void);                                                          // Which LEDs are lit.
void NABUPoke(uint16_t address,uint8_t data);                                       // Write memory (RAM).
uint8_t NABUPeek(uint16_t address);                                                 // Memory as the Z80 sees it.
uint8_t NABUGetControl(void);                                                       // The control register (port $00).
bool NABUQuickload(const uint8_t *data,uint32_t size);                              // A .nabu file into RAM, and run it.
void NABUKeyboardSend(const uint8_t *bytes,int count);                              // Bytes from the keyboard.
bool NABUKeyboardBusy(void);                                                        // Some not yet sent.
int NABUKeyboardLeft(void);                                                         // Bytes not yet sent
#define NABU_TYPING_SIZE    (60)                                                    // The most there can be
void NABUKeyboardWait(void);                                                        // Ignore the keys down now, until they go up
void NABUSetBreak(bool on);                                                         // LD H,H stops in the debugger
bool NABUGetBreak(void);
void NABURedrawAll(void);                                                           // (Something has been drawn over it.)
bool NABUQuickloadFile(const char *name);                                           // Load a .nabu from the storage, run it
void NABUKeyboardType(const char *text);                                            // Type text (\r : GO, \xNN a byte)

extern uint64_t nabuTimeCPU,nabuTimeOther;                                          // Microseconds spent, ever
extern uint64_t nabuTStates;                                                        // Run, ever
//
//      Running it at the right speed (nabu_run.c)
//
#define NABU_MAX_SPEED      (16)                                                    // Times real speed ; 0 is flat out
bool NABUUpdate(void);                                                              // Run a frame if it is time : true if it did
void NABUSetSpeed(int times);                                                       // 1-16 ; 0 flat out
int NABUGetSpeed(void);
void NABUPause(bool on);
bool NABUIsPaused(void);
void NABURunFrames(uint32_t frames);                                                // Run them, then pause
uint32_t NABUFramesLeft(void);
uint32_t NABUGetFramesDrawn(void);                                                  // Ever
void NABUDrawNextFrame(void);                                                       // Whatever the speed (a screenshot)
void NABUStartClock(void);                                                          // Time starts again from now
const char *NABUBuildCommit(void);
