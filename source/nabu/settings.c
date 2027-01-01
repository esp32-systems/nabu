// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   Keeps the menu's settings in a file on the storage.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is nabu.cfg : a line for each, its name and what it is. A line that isn't known, or a
//      number that can't be, is ignored. It is written when the menu closes, if something was changed,
//      and when the weather program sets where it is for. The command line's options are used after it
//      is read, and aren't kept.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "adaptor_module.h"
#include "hcca_module.h"
#include "nabu_module.h"
#include "network_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/nabu.cfg"
#else
#define FILE_NAME       "/software/nabu/nabu.cfg"                                   // The rest of the card is for other things.
#endif
#define FILE_SIZE       (1024)                                                      // The most that is read

static int _GetBreak(void) { return NABUGetBreak(); }
static void _SetBreak(int on) { NABUSetBreak(on != 0); }
static int _GetNetwork(void) { return NETIsOn(); }
static void _SetNetwork(int on) { NETSetOn(on != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "speed",0,NABU_MAX_SPEED,NABUGetSpeed,NABUSetSpeed },                         // Times real speed, 0 for flat out
    { "network",0,1,_GetNetwork,_SetNetwork },                                      // On
    { "zone",0,NET_ZONES - 1,NETGetZone,NETSetZone },                               // Its number, in clock.c
    { "quick",0,1,HCCAGetQuick,HCCASetQuick },                                      // Programs load quickly
    { "server",0,65535,ADPGetServerPort,ADPSetServerPort },                         // Its port, 0 for none
    { "rom",0,1,NABUGetLargeROM,NABUSetLargeROM },                                  // The 8K one
    { "break",0,1,_GetBreak,_SetBreak }                                             // LD H,H stops in the debugger
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

static const struct {                                                               // Those that are text
    const char *name;
    const char *(*get)(void);
    void (*set)(const char *value);
} texts[] = {
    { "channel",ADPGetChannel,ADPSetChannel },                                      // Nothing for none
    { "weather",ADPGetWeatherLocation,ADPSetWeatherLocation }
};

#define TEXTS           ((int)(sizeof(texts) / sizeof(texts[0])))

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 */
void SETLoad(void) {
    char data[FILE_SIZE+1];
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        char *value = strchr(line,' ');
        if (value == NULL) continue;
        *value++ = '\0';
        const int number = atoi(value);
        for (int i = 0;i < SETTINGS;i++) {
            if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) settings[i].set(number);
        }
        for (int i = 0;i < TEXTS;i++) if (strcmp(line,texts[i].name) == 0) texts[i].set(value);
    }
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    for (int i = 0;i < TEXTS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %s\n",texts[i].name,texts[i].get());
    #ifndef RUNTIME
    if (STGIsAvailable()) FSCreateDirectory("/software"),FSCreateDirectory("/software/nabu");
    #endif
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
