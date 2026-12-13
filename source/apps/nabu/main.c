// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The NABU PC
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the NABU in real time, a frame (a 60th of a second) at a time. F10 is the
//      debugger. Changes in the network's state are logged (the menu will show them).
//
//      Quickload : if the storage (the SD card, or the PC's storage directory) has a file
//      quickload.nabu, it is loaded and run instead of the ROM's start. (Until the menu, in
//      phase 11, can choose one ; it is also a fast start.)
//
//      The control link (library/control, source/scripts/control.py) works between frames :
//      files on the storage, typing, memory, reset.
//
//      In the runtime, these options can be given too (as make run ARGS="...") :
//
//          -frames <n>         Stop after n frames (a 60th of a second each)
//          -screenshot <file>  With -frames : save the display (.bmp) first
//          -type <text>        Type text on the NABU keyboard (\r is GO, \xNN any byte,
//                              \w wait half a second)
//          -typeat <n>         at frame n (default 120 : 2 seconds)
//          -load <file>        Quickload this .nabu file (instead of quickload.nabu)
//          -cycle <n>          cloud.nabu.ca cycle 1-4 for segments (0 : none ; default 2)
//          -channel <name>     A catalogue program (e.g. WEATHER.NABU) or "cycle N raw"
//          -adaptor <host:port>  Use a real adaptor there, instead of the built-in one
//          -hccalog <file>     Log the HCCA's bytes, both ways, to a file
//          -menu <frame>       Open the menu at that frame (for testing : F12 does it)
//
//      The runtime's own : -debug starts in the debugger, -headless has no window.
//

#include "nabu.h"
#include "z80_module.h"
#include "control_module.h"
#include "adaptor_module.h"
#include "hcca_module.h"
#include <string.h>
#include <stdlib.h>

static const char *screenshot = NULL;
static int framesOption = 0;
static const char *typeText = NULL;
static int typeAt = 120;
static const char *loadFile = NULL;
static int menuAt = -1;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-typeat") == 0) typeAt = atoi(value);
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-cycle") == 0) { ADPSetCycle(atoi(value));NABUSettingsChannelGiven(); }
        if (strcmp(option,"-channel") == 0) { ADPSetChannel(value);NABUSettingsChannelGiven(); }
        if (strcmp(option,"-menu") == 0) menuAt = atoi(value);
        if (strcmp(option,"-hccalog") == 0) HCCASetLog(value);
        if (strcmp(option,"-adaptor") == 0 && !ADPSetExternal(value)) LOG("-adaptor needs host:port");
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
 * @brief      Save the display as a 24 bit BMP (-screenshot).
 */
static void _Screenshot(const char *name) {
    uint8_t *fb = DSPGetFrameBuffer();
    FILE *f = fopen(name,"wb");
    if (f == NULL || fb == NULL) { LOG("Can't write %s",name);if (f) fclose(f);return; }
    uint32_t size = 54 + DSP_STRIDE * DSP_HEIGHT;
    uint8_t header[54] = { 'B','M' };
    #define PUT32(o,v) { header[o] = (v) & 0xFF;header[o+1] = ((v) >> 8) & 0xFF;header[o+2] = ((v) >> 16) & 0xFF;header[o+3] = (v) >> 24; }
    PUT32(2,size);PUT32(10,54);PUT32(14,40);PUT32(18,DSP_WIDTH);PUT32(22,DSP_HEIGHT);
    header[26] = 1;header[28] = 24;
    PUT32(34,DSP_STRIDE * DSP_HEIGHT);
    fwrite(header,1,54,f);
    for (int y = DSP_HEIGHT - 1;y >= 0;y--) fwrite(fb + y * DSP_STRIDE,1,DSP_STRIDE,f);
    fclose(f);
    LOG("Saved %s",name);
}

/**
 * @brief      Log the network's state when it changes.
 */
static void _LogNetwork(void) {
    static char shown[64] = "";
    char now[64];
    NETDescribe(now,sizeof(now));
    if (strcmp(now,shown) != 0) { strcpy(shown,now);LOG("%s",now); }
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
    NETInitialise();
    NABUSettingsInitialise();
    _Options();
    if (!NABUInitialise()) {
        LOG("Cannot start the NABU");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    NABULoadSettings();
    if (loadFile != NULL) NABUQuickloadFile(loadFile);
    else {
        int32_t h = FSOpen("quickload.nabu");
        if (h >= 0) { FSClose(h);NABUQuickloadFile("quickload.nabu"); }
    }
    LOG("NABU running : F10 the debugger, F12 the menu");
    uint64_t next = COMClockMicroseconds(),busy = 0,emulated = 0;
    uint32_t frames = 0,totalFrames = 0;
    bool wasFast = false;
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        uint64_t now = COMClockMicroseconds();
        if (NABUMenuUpdate() || CTLIsPaused()) {                                    // (Stopped : no catching up after.)
            next = now;
            if (menuAt >= 0 && (int)totalFrames >= menuAt && framesOption > 0) {       // (-menu's screenshot.)
                if (screenshot != NULL) _Screenshot(screenshot);
                #ifdef RUNTIME
                SYSExit(0);
                #endif
                framesOption = 0;
            }
        }
        else if (NABUIsFast()) {                                                    // Flat out : frames back to back for
            SNDMute(true);wasFast = true;                                           // 15ms, one in eight drawn.
            while (COMClockMicroseconds() - now < 15000) {
                NABUSkipDrawing(++totalFrames % 8 != 0);
                NABURunFrame();
            }
            NABUSkipDrawing(false);
            next = COMClockMicroseconds();
        }
        else if (now >= next) {
            if (now - next > 200000) next = now;                                    // Too far behind : catch up.
            if (wasFast) { SNDMute(false);wasFast = false; }                        // (Only then : the debugger mutes too.)
            NABURunFrame();
            next += NABUFrameMicroseconds();
            emulated += NABUFrameMicroseconds();
            busy += COMClockMicroseconds() - now;
            totalFrames++;
            if (totalFrames % 30 == 0) _LogNetwork();
            if (typeText != NULL && (int)totalFrames == typeAt) _TypeNext();
            if ((int)totalFrames == menuAt) NABUMenuOpen();
            if (framesOption > 0 && (int)totalFrames >= framesOption) {
                if (screenshot != NULL) _Screenshot(screenshot);
                #ifdef RUNTIME
                SYSExit(0);
                #endif
                framesOption = 0;
            }
            if (++frames == 300) {                                                  // Every 5 seconds, how busy.
                LOG("%u%% busy (Z80 %u%%, video and sound %u%%), PC $%04X, %uK free",
                    (unsigned)(busy * 100 / emulated),(unsigned)(nabuTimeCPU * 100 / emulated),
                    (unsigned)(nabuTimeOther * 100 / emulated),
                    z80.pc,(unsigned)(COMGetFreeSystemMemory() / 1024));
                frames = 0;busy = emulated = 0;nabuTimeCPU = nabuTimeOther = 0;
            }
        }
        COMUpdate();
    }
    return 0;
}
