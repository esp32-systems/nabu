// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_display.c
//      Purpose :   The NABU's picture on the display : TMS9918A lines, and the LEDs.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The TMS9918A draws 240 lines of 320 pixels (the picture, 256 x 192, in its border).
//      Each pixel is 4 x 3 on the 1280 x 720 display. A line is only copied to the display
//      when it is not what is there already (a hash of the line is kept), as most do not
//      change from frame to frame.
//
//      The front panel's three LEDs are drawn as small lamps in the bottom right of the
//      border : green (Check), red (Alert), yellow (Pause).
//

#include "nabu.h"
#include "nabu_local.h"
#include <string.h>

#define SCALE_X         (DSP_WIDTH / TMS_LINE_PIXELS)                               // 4
#define SCALE_Y         (DSP_HEIGHT / TMS_DISPLAY_LINES)                            // 3
#define LED_TOP         (TMS_TOP_BORDER + TMS_ACTIVE_LINES + 12)                    // The lamps' lines
#define LED_LINES       (5)
#define LED_X           (TMS_LINE_PIXELS - 64)                                      // The first lamp
#define LED_WIDTH       (10)
#define LED_GAP         (16)

#define COLOUR_LED      (16)                                                        // Colours 16-21 : the lamps,
#define COLOUR_COUNT    (22)                                                        // lit then unlit, by LED.

static uint8_t colourBytes[COLOUR_COUNT][3];                                        // Each colour : blue, green, red.
static uint32_t lineHash[TMS_DISPLAY_LINES];
static bool lineValid[TMS_DISPLAY_LINES];
static bool skipDrawing = false;

/**
 * @brief      Set up the colours.
 */
void NABUDisplayInitialise(void) {
    static const uint32_t leds[3] = { 0x30FF30,0xFF3030,0xFFE030 };
    for (int i = 0;i < COLOUR_COUNT;i++) {
        uint32_t rgb;
        if (i < 16) rgb = TMSGetColour(i);
        else {
            rgb = leds[(i - COLOUR_LED) % 3];
            if (i >= COLOUR_LED + 3) rgb = (rgb >> 2) & 0x3F3F3F;                   // (Unlit : dim.)
        }
        colourBytes[i][0] = rgb & 0xFF;colourBytes[i][1] = (rgb >> 8) & 0xFF;colourBytes[i][2] = rgb >> 16;
    }
    NABURedrawAll();
}

/**
 * @brief      Draw every line again, next time (the debugger has been over it).
 */
void NABURedrawAll(void) {
    memset(lineValid,0,sizeof(lineValid));
}

void NABUSkipDrawing(bool skip) {
    skipDrawing = skip;
}

/**
 * @brief      Draw display line 'row' (0-239) : the TMS9918A's line, the lamps on it.
 */
void NABUDisplayLine(int row) {
    if (skipDrawing) { TMSSkipLine(row);return; }
    static uint8_t line[TMS_LINE_PIXELS];
    TMSDrawLine(row,line);
    uint8_t backdrop = TMSGetRegister(7) & 15;
    for (int i = 0;i < TMS_LINE_PIXELS;i++) if (line[i] == 0) line[i] = backdrop;   // (0 shows the backdrop.)
    if (row >= LED_TOP && row < LED_TOP + LED_LINES) {
        uint8_t lit = NABUGetLEDs();
        for (int n = 0;n < 3;n++) {
            uint8_t c = COLOUR_LED + n + ((lit & (1 << n)) ? 0 : 3);
            memset(line + LED_X + n * LED_GAP,c,LED_WIDTH);
        }
    }
    uint32_t hash = 2166136261u;                                                    // (FNV-1a)
    for (int i = 0;i < TMS_LINE_PIXELS;i++) hash = (hash ^ line[i]) * 16777619u;
    if (lineValid[row] && lineHash[row] == hash) return;
    lineValid[row] = true;lineHash[row] = hash;
    uint8_t *out = DSPRowBuffer();
    uint8_t *p = out;
    for (int i = 0;i < TMS_LINE_PIXELS;i++) {
        const uint8_t *c = colourBytes[line[i]];
        for (int r = 0;r < SCALE_X;r++) { *p++ = c[0];*p++ = c[1];*p++ = c[2]; }
    }
    DSPRowOutput(out,0,DSP_STRIDE,row * SCALE_Y,SCALE_Y);
}
