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
//      debugger. Until the TMS9918A is there (documents/plan.md, phase 3) the screen shows
//      the front panel LEDs and the state of the network.
//
//      In the runtime, these options can be given too (as make run ARGS="...") :
//
//          -frames <n>         Stop after n frames (a 60th of a second each)
//          -screenshot <file>  With -frames : save the display (.bmp) first
//
//      The runtime's own : -debug starts in the debugger, -headless has no window.
//

#include "nabu.h"
#include "z80_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#include <string.h>
#include <stdlib.h>

#define SCALE           (4)                                                         // Font pixels are 4 x 4
#define CELL_W          (6 * SCALE)
#define CELL_H          (10 * SCALE)
#define COLOUR_PAPER    (0x000040)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFFF40)
#define COLOUR_GOOD     (0x40FF40)
#define COLOUR_BAD      (0xFF6040)

extern uint8_t debuggerFont[];                                                      // 5 x 7, $20-$7F (the debugger's)

static const char *screenshot = NULL;
static int framesOption = 0;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
    }
}

/**
 * @brief      Draw a line of text, centred, on text row 'row'.
 */
static void _Print(int row,const char *s,uint32_t colour) {
    int x0 = (DSP_WIDTH - (int)strlen(s) * CELL_W) / 2,y0 = row * CELL_H;
    DSPFillRect(0,y0,DSP_WIDTH,CELL_H,COLOUR_PAPER);
    for (;*s != '\0';s++,x0 += CELL_W) {
        char c = (*s < 0x20 || *s > 0x7F) ? '?' : *s;
        const uint8_t *glyph = debuggerFont + (c - 0x20) * 5;
        for (int column = 0;column < 5;column++) {
            for (int line = 0;line < 7;line++) {
                if (glyph[column] & (1 << line)) {
                    DSPFillRect(x0 + column * SCALE,y0 + (line + 1) * SCALE,SCALE,SCALE,colour);
                }
            }
        }
    }
    DSPFlush(y0,CELL_H);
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
 * @brief      Is the debugger on the screen ? (Nothing else is drawn then.)
 */
static bool _DebuggerShowing(void) {
    #ifdef CPU_DEBUGGER
    return DBGIsShowing();
    #else
    return false;
    #endif
}

/**
 * @brief      Show the network's state and the LEDs, if they have changed.
 */
static void _ShowStatus(bool always) {
    static char shownNet[64] = "";
    static int shownLEDs = -1;
    char now[64];
    NETDescribe(now,sizeof(now));
    if (always || strcmp(now,shownNet) != 0) {
        strcpy(shownNet,now);
        _Print(9,now,NETIsUp() ? COLOUR_GOOD : COLOUR_BAD);
        LOG("%s",now);
    }
    int leds = NABUGetLEDs();
    if (always || leds != shownLEDs) {
        shownLEDs = leds;
        static const uint32_t colours[3] = { 0x40FF40,0xFF4040,0xFFFF40 };
        int y = 12 * CELL_H;
        DSPFillRect(0,y,DSP_WIDTH,CELL_H,COLOUR_PAPER);
        for (int i = 0;i < 3;i++) {
            int x = DSP_WIDTH / 2 + (i - 1) * 3 * CELL_W - CELL_W / 2;
            uint32_t c = colours[i];
            if ((leds & (1 << i)) == 0) c = (c >> 2) & 0x3F3F3F;                    // (Unlit : dim.)
            DSPFillRect(x,y,CELL_W,CELL_H - SCALE,c);
        }
        DSPFlush(y,CELL_H);
    }
}

/**
 * @brief      The whole status screen.
 */
static void _DrawScreen(void) {
    DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,COLOUR_PAPER);
    DSPFlush(0,DSP_HEIGHT);
    _Print(5,"NABU PC",COLOUR_TITLE);
    _Print(7,COMPlatformName(),COLOUR_INK);
    _ShowStatus(true);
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
    _DrawScreen();
    LOG("NABU running : F10 the debugger");
    uint64_t next = COMClockMicroseconds(),busy = 0,emulated = 0;
    uint32_t frames = 0,totalFrames = 0;
    bool wasShowing = false;
    while (COMAppRunning()) {
        uint64_t now = COMClockMicroseconds();
        if (now >= next) {
            if (now - next > 200000) next = now;                                    // Too far behind : catch up.
            NABURunFrame();
            next += NABUFrameMicroseconds();
            emulated += NABUFrameMicroseconds();
            busy += COMClockMicroseconds() - now;
            totalFrames++;
            bool showing = _DebuggerShowing();
            if (wasShowing && !showing) _DrawScreen();                              // (The debugger has gone.)
            wasShowing = showing;
            if (!showing && totalFrames % 6 == 0) _ShowStatus(false);
            if (framesOption > 0 && (int)totalFrames >= framesOption) {
                if (screenshot != NULL) _Screenshot(screenshot);
                #ifdef RUNTIME
                SYSExit(0);
                #endif
                framesOption = 0;
            }
            if (++frames == 300) {                                                  // Every 5 seconds, how busy.
                LOG("%u%% busy (Z80 %u%%), PC $%04X, %uK free",
                    (unsigned)(busy * 100 / emulated),(unsigned)(nabuTimeCPU * 100 / emulated),
                    z80.pc,(unsigned)(COMGetFreeSystemMemory() / 1024));
                frames = 0;busy = emulated = 0;nabuTimeCPU = nabuTimeOther = 0;
            }
        }
        COMUpdate();
    }
    return 0;
}
