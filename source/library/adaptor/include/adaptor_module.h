// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_module.h
//      Purpose :   The built-in network adaptor (documents/plan.md, section 5)
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define ADP_SEGMENT_DIRECTORY   "nabu/segments"                                     // On the storage : XXXXXX.pak or .nabu

void ADPInitialise(void);                                                           // Start the adaptor's task.
void ADPReset(void);                                                                // The NABU was reset : start again.
uint32_t ADPGetLastSegment(void);                                                   // Last asked for (debugger, menu)
