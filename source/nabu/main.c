// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The NABU PC emulator
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the NABU in real time, a frame (a 60th of a second) at a time. Scroll Lock stops it, in the
//      debugger (the runtime's -debug starts it stopped), and Print Screen opens the menu.
//
//      Quickload : if the storage has a file quickload.nabu, it is loaded and run instead of the ROM's
//      start.
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -load <file>        Load this .nabu file and run it (instead of quickload.nabu)
//          -channel <name>     A catalogue program (e.g. WEATHER.NABU) or "cycle N raw"
//          -cycle <n>          cloud.nabu.ca cycle 1-4 for segments (0 : none ; default 2)
//          -adaptor <host:port>  Use a real adaptor there, instead of the built-in one
//          -quick <0 or 1>     Programs load as fast as the NABU can take them
//          -server <port>      Others can connect to the NABU by it, 0 for none
//          -rom <4 or 8>       Which ROM : 8 is nabu8k.rom
//          -hccalog <file>     Log the HCCA's bytes, both ways, to a file
//          -speed <n>          Run at n times the speed, 1-16 ; 0 (or max) is flat out
//          -type <text>        Type text on the NABU keyboard (\r is GO, \xNN any byte,
//                              \w wait half a second)
//          -typeat <n>         at frame n (default 120 : 2 seconds)
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file) when it closes
//          -dump <file>        Save memory, all 64K as the Z80 sees it, when it closes
//          -wav <file>         Record the sound, and don't play it
//

#include "nabu.h"
#include "input.h"
#include "menu.h"
#include "roms_module.h"
#include "adaptor_module.h"
#include "ay8910_module.h"                                                          // (-wav : the sound source)
#include "hcca_module.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

//
//      Where quickload.nabu is : on the board, in the computer's own directory.
//
#ifdef RUNTIME
#define HOME            ""
#else
#define HOME            "/software/nabu"
#endif

static ROMFILE romFiles[] = {                                                       // In /systems/roms/nabu
    { "nabu4k.rom",NABU_ROM_SIZE,false,NULL },
    { "nabu8k.rom",NABU_LARGE_ROM_SIZE,true,NULL },                                 // It needn't be there
    { NULL,0,false,NULL }
};

static const char *screenshot = NULL,*dumpFile = NULL,*loadFile = NULL,*typeText = NULL;
static int framesOption = 0,speedOption = -1,typeAt = 120;
static volatile bool saveWanted = false;                                            // The adaptor has changed a setting.
#ifdef RUNTIME
static const char *wavOption = NULL;                                                // -wav <file> : record the sound
static FILE *wavFile = NULL;
static uint32_t wavSamples = 0;                                                     // Written so far
static uint64_t wavDue = 0;                                                         // Samples x 1,000,000 owed
#endif

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-typeat") == 0) typeAt = atoi(value);
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-cycle") == 0) ADPSetCycle(atoi(value));
        if (strcmp(option,"-channel") == 0) ADPSetChannel(value);
        if (strcmp(option,"-quick") == 0) HCCASetQuick(atoi(value));
        if (strcmp(option,"-server") == 0) ADPSetServerPort(atoi(value));
        if (strcmp(option,"-rom") == 0) NABUSetLargeROM(atoi(value) == 8);
        if (strcmp(option,"-hccalog") == 0) HCCASetLog(value);
        if (strcmp(option,"-adaptor") == 0 && !ADPSetExternal(value)) LOG("-adaptor needs host:port");
        #ifdef RUNTIME
        if (strcmp(option,"-wav") == 0) wavOption = value;
        #endif
    }
}

/**
 * @brief      Type the next part of -type's text : up to a \w, which waits half a second.
 */
static void _TypeNext(void) {
    char part[128];
    const char *wait = strstr(typeText,"\\w");
    size_t n = (wait == NULL) ? strlen(typeText) : (size_t)(wait - typeText);
    if (n >= sizeof(part)) n = sizeof(part) - 1;
    memcpy(part,typeText,n);part[n] = '\0';
    NABUKeyboardType(part);
    typeText = (wait == NULL) ? NULL : wait + 2;
    typeAt += 30;
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(screenshot,"wb");
    if (f == NULL) { LOG("Can't write %s",screenshot);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(NABUPeek(a),f);
    return fclose(f) == 0;
}

#ifdef RUNTIME
//
//      -wav <file> : the sound recorded, as a WAV (16 bit stereo, at the sound output's rate).
//      The sound output isn't used, so it is right whatever the speed is : each frame, the samples
//      its time is worth are taken from the sound source, and written. The header is written again at
//      the end, with the size.
//
static void _WavHeader(void) {
    uint32_t rate = SNDGetSampleFrequency(),bytes = wavSamples * 4;
    uint8_t h[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
                      1,0,2,0 };                                                    // PCM, stereo
    #define WPUT32(o,v) { h[o] = (v) & 0xFF;h[o+1] = ((v) >> 8) & 0xFF;h[o+2] = ((v) >> 16) & 0xFF;h[o+3] = (v) >> 24; }
    WPUT32(4,36 + bytes);WPUT32(24,rate);WPUT32(28,rate * 4);
    h[32] = 4;h[34] = 16;                                                           // 4 bytes a sample, 16 bits
    memcpy(h + 36,"data",4);WPUT32(40,bytes);
    fseek(wavFile,0,SEEK_SET);
    fwrite(h,1,sizeof(h),wavFile);
    fseek(wavFile,0,SEEK_END);
}

static void _WavOpen(void) {
    wavFile = fopen(wavOption,"wb");
    if (wavFile == NULL) { LOG("Can't write %s",wavOption);return; }
    _WavHeader();                                                                   // (Room for it : filled in later.)
}

static void _WavFrame(void) {
    if (wavFile == NULL) return;
    wavDue += (uint64_t)SNDGetSampleFrequency() * NABUFrameMicroseconds();          // This frame's samples
    int16_t stereo[2 * 256];
    while (wavDue >= 1000000) {
        int n = (int)(wavDue / 1000000);
        if (n > 256) n = 256;
        AYRender(stereo,n);
        for (int i = 0;i < n;i++) fwrite(&stereo[2 * i],2,2,wavFile);
        wavSamples += n;wavDue -= (uint64_t)n * 1000000;
    }
}

static void _WavClose(void) {
    if (wavFile == NULL) return;
    _WavHeader();
    fclose(wavFile);
    LOG("Saved %s",wavOption);
    wavFile = NULL;
}
#endif

/**
 * @brief      The adaptor's task has changed a setting : it is saved from the main loop.
 */
static void _AdaptorChanged(void) { saveWanted = true; }

/**
 * @brief      Load a program, if there is one to.
 */
static void _Quickload(void) {
    if (loadFile != NULL) { NABUQuickloadFile(loadFile);return; }
    int32_t h = STGIsAvailable() ? FSOpen(HOME "/quickload.nabu") : -1;
    if (h >= 0) { FSClose(h);NABUQuickloadFile(HOME "/quickload.nabu"); }
}

/**
 * @brief      Run the NABU.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    CTLSetWaiting(true);
    if (!ROMLoad("nabu",romFiles,CTLUpdate)) return 1;                              // (It waits until it is there.)
    CTLSetWaiting(false);
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    ADPSetSettingsCallback(_AdaptorChanged);
    NABUGiveLargeROM(romFiles[1].data);
    SETLoad();
    NETInitialise();
    _Options();
    if (!NABUInitialise(romFiles[0].data)) { LOG("There isn't the memory");return 1; }
    if (speedOption >= 0) NABUSetSpeed(speedOption);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    _Quickload();
    LOG("NABU running : Print Screen the menu, Scroll Lock the debugger");
    NABUStartClock();
    #ifdef RUNTIME
    if (wavOption != NULL) { SNDMute(true);_WavOpen(); }                            // (Or it would be taken twice.)
    #endif
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from control.py
        if (saveWanted) { saveWanted = false;SETSave(); }
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the NABU is stopped
        INPUpdate();
        const int next = NABUGetFrameCount() + 1;
        if (framesOption > 0 && next >= framesOption) NABUDrawNextFrame();
        const bool frame = NABUUpdate();
        #ifdef RUNTIME
        if (frame) _WavFrame();
        #endif
        if (frame && typeText != NULL && next == typeAt) _TypeNext();
        if (frame && framesOption > 0 && next >= framesOption) break;
        COMUpdate();
    }
    #ifdef RUNTIME
    _WavClose();
    #endif
    if (screenshot != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
