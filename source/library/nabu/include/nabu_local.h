// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_local.h
//      Purpose :   The NABU PC : shared between the part's own files.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "z80_module.h"
#include "tms9918_module.h"
#include "ay8910_module.h"
#include "hcca_module.h"
#include "adaptor_module.h"
#include "storage_module.h"
#include "net_module.h"
#include "sound_module.h"
#include <stdlib.h>
#include <string.h>

void NABUDisplayInitialise(void);                                                   // nabu_display.c
void NABUDisplayLine(int row);
void NABURedrawAll(void);
void NABUSkipDrawing(bool skip);
void NABUSettingsUpdate(void);                                                      // nabu_settings.c
void NABUKeyboardReset(void);                                                       // The keyboard (nabu_keyboard.c)
void NABUKeyboardFrame(bool active);
void NABUKeyboardLine(void);
bool NABUKeyboardReady(void);
uint8_t NABUKeyboardLast(void);
uint8_t NABUKeyboardRead(int port);
