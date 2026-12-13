// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_settings.c
//      Purpose :   The settings file : what is remembered between runs
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      NABU.CFG, at the top of the storage, is text, a setting a line :
//
//          channel=cycle 2 raw         the channel (a catalogue "Filename" ; empty : none)
//          weather=London, UK          the weather's location (empty : not set)
//          break=on                    LD H,H stops in the debugger (or off)
//
//      Anything else is ignored. Without it, the defaults are used. A command-line option
//      (-channel, -cycle) wins over the file, for that run.
//

#include "nabu.h"
#include "nabu_local.h"
#include <strings.h>

#define SETTINGS_FILE   "NABU.CFG"

static bool channelFromOption = false;
static volatile bool saveWanted = false;

/**
 * @brief      The adaptor's task has changed a setting : save it, from the main loop.
 */
static void _AdaptorChanged(void) {
    saveWanted = true;
}

void NABUSettingsInitialise(void) {
    ADPSetSettingsCallback(_AdaptorChanged);
}

/**
 * @brief      Save the settings if the adaptor has changed one (the main loop).
 */
void NABUSettingsUpdate(void) {
    if (saveWanted) { saveWanted = false;NABUSaveSettings(); }
}

/**
 * @brief      The channel was given on the command line : don't take the file's.
 */
void NABUSettingsChannelGiven(void) {
    channelFromOption = true;
}

/**
 * @brief      Read the settings.
 */
void NABULoadSettings(void) {
    if (!STGIsAvailable()) return;
    int32_t h = FSOpen(SETTINGS_FILE);
    if (h < 0) return;
    char text[1024];
    int32_t n = FSRead(h,text,sizeof(text) - 1);
    FSClose(h);
    if (n <= 0) return;
    text[n] = '\0';
    char *line = strtok(text,"\r\n");
    while (line != NULL) {
        if (strncasecmp(line,"channel=",8) == 0 && !channelFromOption) ADPSetChannel(line + 8);
        if (strncasecmp(line,"weather=",8) == 0) ADPSetWeatherLocation(line + 8);
        if (strncasecmp(line,"break=",6) == 0) z80.ldhhBreak = (strcasecmp(line + 6,"off") != 0);
        line = strtok(NULL,"\r\n");
    }
    LOG("Settings : channel \"%s\", weather \"%s\", break %s",ADPGetChannel(),ADPGetWeatherLocation(),
                        z80.ldhhBreak ? "on" : "off");
}

/**
 * @brief      Write the settings.
 */
void NABUSaveSettings(void) {
    if (!STGIsAvailable()) return;
    char text[512];
    snprintf(text,sizeof(text),"channel=%s\nweather=%s\nbreak=%s\n",ADPGetChannel(),ADPGetWeatherLocation(),
                        z80.ldhhBreak ? "on" : "off");
    if (FSCreate(SETTINGS_FILE) != 0) { LOG("Can't write %s",SETTINGS_FILE);return; }
    int32_t h = FSOpen(SETTINGS_FILE);
    if (h < 0) return;
    FSWrite(h,text,strlen(text));
    FSClose(h);
}
