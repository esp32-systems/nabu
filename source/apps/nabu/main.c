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
//      In the runtime, these options can be given too (as make run ARGS="...") :
//
//          -frames <n>         Stop after n frames (a 60th of a second each)
//          -screenshot <file>  With -frames : save the display (.bmp) first
//          -type <text>        Type text on the NABU keyboard (\r is GO)
//          -typeat <n>         at frame n (default 120 : 2 seconds)
//
//      The runtime's own : -debug starts in the debugger, -headless has no window.
//

#include "nabu.h"
#include "z80_module.h"
#include <string.h>
#include <stdlib.h>

static const char *screenshot = NULL;
static int framesOption = 0;
static const char *typeText = NULL;
static int typeAt = 120;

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
    }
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
    _Options();
    if (!NABUInitialise()) {
        LOG("Cannot start the NABU");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    LOG("NABU running : F10 the debugger");
    uint64_t next = COMClockMicroseconds(),busy = 0,emulated = 0;
    uint32_t frames = 0,totalFrames = 0;
    while (COMAppRunning()) {
        uint64_t now = COMClockMicroseconds();
        if (now >= next) {
            if (now - next > 200000) next = now;                                    // Too far behind : catch up.
            NABURunFrame();
            next += NABUFrameMicroseconds();
            emulated += NABUFrameMicroseconds();
            busy += COMClockMicroseconds() - now;
            totalFrames++;
            if (totalFrames % 30 == 0) _LogNetwork();
            if (typeText != NULL && (int)totalFrames == typeAt) NABUKeyboardType(typeText);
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
