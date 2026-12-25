// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tms9918.c
//      Purpose :   TMS9918A Video Display Processor
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from the TMS9918A data manual (Texas Instruments) ; the V9958 in the pugputer
//      project, which has the TMS9918A modes, was used to check it.
//
//      Ports :     0   VRAM data : reads come from a read-ahead buffer, which is then
//                      refilled. Reads and writes move the address on (it wraps at 16K).
//                  1   Control (write) : two bytes. If the second has bit 7 set it is a
//                      register write (value, then $80 + register) ; otherwise it is the
//                      address (low, then high in bits 0-5), bit 6 set for writing ; for
//                      reading the buffer is filled straight away.
//                      Status (read) : F (7) frame, 5S (6) fifth sprite, C (5) coincidence,
//                      bits 4-0 the fifth sprite's number. Reading it clears F, 5S and C,
//                      and the control byte latch.
//
//      Registers : 0   M3 (bit 1), external video (bit 0, not used)
//                  1   4/16K (7), BLANK (6 : 0 = the picture is off), IE (5), M1 (4),
//                      M2 (3), SIZE (1 : 16 x 16 sprites), MAG (0 : sprites doubled)
//                  2   Name table        (R2 & $0F) * $400
//                  3   Colour table      R3 * $40 (Graphics II : bit 7, and a mask)
//                  4   Pattern table     (R4 & 7) * $800 (Graphics II : bit 2, and a mask)
//                  5   Sprite attributes (R5 & $7F) * $80
//                  6   Sprite patterns   (R6 & 7) * $800
//                  7   Text colour (high nibble), backdrop (low nibble)
//
//      Modes : Graphics I (none of M1-M3), Graphics II (M3), Multicolour (M2), Text (M1).
//
//      Sprites : 32, each 4 bytes (Y, X, pattern, early clock (7) and colour) ; a Y of $D0
//      ends the list. A sprite is shown from line Y+1. Only four are shown on a line : the
//      fifth sets 5S and its number. Two sprites' pixels on the same place set C (this is
//      for the pattern's bits, whatever the colour, and only in the picture).
//

#include "tms9918_module.h"
#include "common_module.h"
#include <string.h>
#include <stdlib.h>
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

static uint8_t *vram = NULL;
static uint8_t reg[8];
static uint8_t status;
static uint16_t address;
static uint8_t readAhead;
static uint8_t latch;
static bool latched;

//
//      The TMS9918A's colours (0 is transparent : the backdrop shows through).
//
static const uint32_t colours[16] = {
    0x000000,0x000000,0x21C842,0x5EDC78,0x5455ED,0x7D76FC,0xD4524D,0x42EBF5,
    0xFC5554,0xFF7978,0xD4C154,0xE6CE80,0x21B03B,0xC95BBA,0xCCCCCC,0xFFFFFF
};

// *******************************************************************************************
//
//                                      Set up and ports
//
// *******************************************************************************************

void TMSInitialise(void) {
    if (vram == NULL) {                                                             // Internal RAM : it is read for
        #ifdef RUNTIME                                                              // every line drawn.
        vram = malloc(TMS_VRAM_SIZE);
        #else
        vram = heap_caps_malloc(TMS_VRAM_SIZE,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        #endif
        if (vram == NULL) { ERROR("No memory for VRAM");return; }
        memset(vram,0,TMS_VRAM_SIZE);
    }
    TMSReset();
}

/**
 * @brief      Reset : the registers, the status and the latch are cleared (so the
 *             picture is off). The VRAM keeps what it had, as on the real chip.
 */
void TMSReset(void) {
    memset(reg,0,sizeof(reg));
    status = 0;address = 0;readAhead = 0;latch = 0;latched = false;
}

void TMSWrite(int port,uint8_t data) {
    if ((port & 1) == 0) {                                                          // VRAM data
        latched = false;
        vram[address] = data;
        readAhead = data;
        address = (address + 1) & (TMS_VRAM_SIZE - 1);
        return;
    }
    if (!latched) {                                                                 // Control : first byte. (It is
        latch = data;latched = true;                                                // the address's low byte at once,
        address = (address & 0x3F00) | data;                                        // as on the real chip.)
        return;
    }
    latched = false;
    if (data & 0x80) {                                                              // Register write
        reg[data & 7] = latch;
    } else {                                                                        // VRAM address
        address = ((data & 0x3F) << 8) | latch;
        if ((data & 0x40) == 0) {                                                   // For reading : fill the buffer.
            readAhead = vram[address];
            address = (address + 1) & (TMS_VRAM_SIZE - 1);
        }
    }
}

uint8_t TMSRead(int port) {
    latched = false;
    if ((port & 1) == 0) {                                                          // VRAM data
        uint8_t data = readAhead;
        readAhead = vram[address];
        address = (address + 1) & (TMS_VRAM_SIZE - 1);
        return data;
    }
    uint8_t data = status;                                                          // Status : F, 5S, C are cleared.
    status &= 0x1F;
    return data;
}

bool TMSInterrupt(void) {
    return (status & 0x80) != 0 && (reg[1] & 0x20) != 0;
}

void TMSEndOfPicture(void) {
    status |= 0x80;
}

uint32_t TMSGetColour(int colour) { return colours[colour & 15]; }
uint8_t TMSGetRegister(int r) { return reg[r & 7]; }
uint8_t TMSGetStatus(void) { return status; }
uint16_t TMSGetAddress(void) { return address; }
uint8_t TMSPeekVRAM(uint16_t a) { return vram[a & (TMS_VRAM_SIZE - 1)]; }

// *******************************************************************************************
//
//                                      The picture
//
// *******************************************************************************************

/**
 * @brief      Eight pixels from a pattern byte : bit 7 is the leftmost.
 */
static inline void _Eight(uint8_t *p,uint8_t pattern,uint8_t fg,uint8_t bg) {
    for (int b = 0x80;b != 0;b >>= 1) *p++ = (pattern & b) ? fg : bg;
}

/**
 * @brief      Graphics I : 32 x 24 characters, 8 x 8, colours by groups of 8 characters.
 */
static void _GraphicsI(int line,uint8_t *p) {
    uint16_t names = (reg[2] & 0x0F) << 10,patterns = (reg[4] & 7) << 11,colourTable = reg[3] << 6;
    const uint8_t *row = vram + names + (line >> 3) * 32;
    for (int x = 0;x < 32;x++,p += 8) {
        uint8_t name = row[x];
        uint8_t c = vram[colourTable + (name >> 3)];
        _Eight(p,vram[patterns + name * 8 + (line & 7)],c >> 4,c & 15);
    }
}

/**
 * @brief      Graphics II : each third of the screen has its own 256 patterns and their
 *             colours (a colour byte for each pattern line). R3 and R4's low bits mask the
 *             tables, as on the real chip.
 */
static void _GraphicsII(int line,uint8_t *p) {
    uint16_t names = (reg[2] & 0x0F) << 10;
    uint16_t patternBase = (reg[4] & 0x04) << 11,patternMask = ((reg[4] & 0x03) << 11) | 0x7FF;
    uint16_t colourBase = (reg[3] & 0x80) << 6,colourMask = ((reg[3] & 0x7F) << 6) | 0x3F;
    const uint8_t *row = vram + names + (line >> 3) * 32;
    int third = (line >> 6) << 8;
    for (int x = 0;x < 32;x++,p += 8) {
        int offset = ((third + row[x]) << 3) | (line & 7);
        uint8_t c = vram[colourBase | (offset & colourMask)];
        _Eight(p,vram[patternBase | (offset & patternMask)],c >> 4,c & 15);
    }
}

/**
 * @brief      Multicolour : 64 x 48 blocks of 4 x 4 pixels, two colours from each
 *             pattern byte (left in the high nibble).
 */
static void _Multicolour(int line,uint8_t *p) {
    uint16_t names = (reg[2] & 0x0F) << 10,patterns = (reg[4] & 7) << 11;
    const uint8_t *row = vram + names + (line >> 3) * 32;
    int which = ((line >> 3) & 3) * 2 + ((line >> 2) & 1);
    for (int x = 0;x < 32;x++,p += 8) {
        uint8_t c = vram[patterns + row[x] * 8 + which];
        for (int i = 0;i < 4;i++) { p[i] = c >> 4;p[i+4] = c & 15; }
    }
}

/**
 * @brief      Text : 40 x 24 characters, 6 x 8 (the left 6 bits of each pattern byte),
 *             in R7's two colours, with 8 pixels of backdrop each side. No sprites.
 */
static void _Text(int line,uint8_t *p) {
    uint16_t names = (reg[2] & 0x0F) << 10,patterns = (reg[4] & 7) << 11;
    uint8_t fg = reg[7] >> 4,bg = reg[7] & 15;
    const uint8_t *row = vram + names + (line >> 3) * 40;
    memset(p,bg,8);memset(p + 248,bg,8);
    p += 8;
    for (int x = 0;x < 40;x++) {
        uint8_t pattern = vram[patterns + row[x] * 8 + (line & 7)];
        for (int b = 0x80;b != 0x02;b >>= 1) *p++ = (pattern & b) ? fg : bg;
    }
}

/**
 * @brief      The sprites on a picture line, over the pixels (256 of them). Also sets
 *             5S and C.
 */
static void _Sprites(int line,uint8_t *p) {
    uint16_t attributes = (reg[5] & 0x7F) << 7,patterns = (reg[6] & 7) << 11;
    int size = (reg[1] & 0x02) ? 16 : 8;
    int mag = (reg[1] & 0x01) ? 2 : 1;
    int shown[4],count = 0;
    for (int i = 0;i < 32;i++) {                                                    // Which are on this line.
        const uint8_t *a = vram + attributes + i * 4;
        if (a[0] == 0xD0) break;
        int dy = (line - a[0] - 1) & 0xFF;                                          // (Y-1 is the line before it,
        if (dy >= size * mag) continue;                                             // Y above $E0 is just above
        if (count == 4) {                                                           // the top.)
            if ((status & 0x40) == 0) status = (status & 0xE0) | 0x40 | i;
            break;
        }
        shown[count++] = i;
    }
    static uint8_t used[256];                                                       // Has a sprite's pixel.
    if (count == 0) return;
    memset(used,0,sizeof(used));
    for (int n = 0;n < count;n++) {                                                 // First (0) is on top.
        const uint8_t *a = vram + attributes + shown[n] * 4;
        int dy = ((line - a[0] - 1) & 0xFF) / mag;
        int x = a[1] - ((a[3] & 0x80) ? 32 : 0);
        uint8_t colour = a[3] & 15;
        uint8_t name = (size == 16) ? (a[2] & 0xFC) : a[2];
        const uint8_t *pattern = vram + patterns + name * 8 + dy;
        uint16_t bits = pattern[0] << 8;
        if (size == 16) bits |= pattern[16];                                        // (The right half, 16 bytes on.)
        for (int i = 0;i < size * mag;i++,x++) {
            if ((bits & (0x8000 >> (i / mag))) == 0 || x < 0 || x > 255) continue;
            if (used[x]) { status |= 0x20;continue; }                               // Coincidence : under the other.
            used[x] = 1;
            if (colour != 0) p[x] = colour;
        }
    }
}

/**
 * @brief      A display line that isn't being drawn : only its sprites' flags (5S and C) are worked
 *             out, as a program can be waiting for them.
 */
void TMSSkipLine(int row) {
    static uint8_t pixels[256];
    int line = row - TMS_TOP_BORDER;
    if (line >= 0 && line < TMS_ACTIVE_LINES && (reg[1] & 0x50) == 0x40) _Sprites(line,pixels);
}

/**
 * @brief      Draw a display line (see tms9918_module.h).
 */
void TMSDrawLine(int row,uint8_t *pixels) {
    uint8_t backdrop = reg[7] & 15;
    int line = row - TMS_TOP_BORDER;
    if (line < 0 || line >= TMS_ACTIVE_LINES || (reg[1] & 0x40) == 0) {             // Border, or the picture is off.
        memset(pixels,backdrop,TMS_LINE_PIXELS);
        return;
    }
    memset(pixels,backdrop,TMS_BORDER);
    memset(pixels + TMS_BORDER + 256,backdrop,TMS_BORDER);
    uint8_t *p = pixels + TMS_BORDER;
    bool m1 = (reg[1] & 0x10) != 0,m2 = (reg[1] & 0x08) != 0,m3 = (reg[0] & 0x02) != 0;
    if (m1) { _Text(line,p);return; }
    if (m2) _Multicolour(line,p);
    else if (m3) _GraphicsII(line,p);
    else _GraphicsI(line,p);
    _Sprites(line,p);
}
