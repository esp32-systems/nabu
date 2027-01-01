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

#define ADP_SEGMENT_DIRECTORY   "software/nabu/segments"                              // On the storage : XXXXXX.pak or .nabu
#define ADP_DEFAULT_CHANNEL     "cycle 2 raw"                                       // 1984 v2 : the most complete
#define ADP_STORE_DIRECTORY     "software/nabu/store"                                //  RetroNET's files

void ADPInitialise(void);                                                           // Start the adaptor's task.
void ADPReset(void);                                                                // The NABU was reset : start again.
uint32_t ADPGetLastSegment(void);                                                   // Last asked for (debugger, menu)
void ADPSetCycle(int cycle);                                                        // cloud.nabu.ca cycle 1-4 (0 : none)
void ADPSetChannel(const char *name);                                               // "cycle N raw", a program's file, or ""
const char *ADPGetChannel(void);
void ADPSetServerPort(int port);                                                    // Others can connect to the NABU. 0 : no
int ADPGetServerPort(void);
bool ADPSetExternal(const char *hostPort);                                          // The PC : a real adaptor at host:port
bool ADPIsExternal(void);
void ADPSetWeatherLocation(const char *location);                                   // A place, or "latitude,longitude"
const char *ADPGetWeatherLocation(void);
void ADPSetSettingsCallback(void (*callback)(void));                                // Called when the NABU changes one
