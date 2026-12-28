// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hcca_module.h
//      Purpose :   The HCCA : the NABU's TR1863 UART, and the link to the network adaptor
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define HCCA_BYTE_CYCLES    (320)                                                   // 10 bits at 111,860 baud, in Z80
                                                                                    // cycles (3,579,545 / 11,186).
//
//      The emulation's side (the TR1863 at port 80h).
//
void HCCAReset(void);
void HCCARun(int cycles);                                                           // Time passes : bytes move.
uint8_t HCCARead(void);                                                             // Port 80h : the byte received.
void HCCAWrite(uint8_t byte);                                                       // Port 80h : send a byte.
bool HCCAReceiveReady(void);                                                        // A byte is waiting (interrupt 0).
bool HCCATransmitEmpty(void);                                                       // Ready for another (interrupt 1).
uint8_t HCCALastByte(bool fromNABU);                                                // (The debugger.)
void HCCASetLog(const char *fileName);                                              // Log the bytes to a file (NULL : off)
void HCCASetQuick(int on);                                                          // As fast as the NABU can read them
int HCCAGetQuick(void);
//
//      The adaptor's side (another task : these do not wait).
//
int HCCAAdaptorRead(void);                                                          // Next byte the NABU sent, or -1.
bool HCCAAdaptorWrite(uint8_t byte);                                                // Send to the NABU : false if full.
void HCCAAdaptorClear(void);                                                        // Drop what the NABU sent (reset).
