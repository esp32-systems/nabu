// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_machine.c
//      Purpose :   The NABU PC : memory, the control register, the I/O map, running.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Memory is 64K of RAM. While bit 0 of the control register (port $00) is 0, as it is
//      after a reset, reads of $0000-$0FFF come from the 4K ROM instead ; writes always go
//      to the RAM.
//
//      The control register (NABU Technical Manual, and MAME) :
//
//          D0  ROM select : 1 = the ROM is switched out
//          D1  Video switch : the NABU's own picture, not the TV's
//          D2  Printer strobe
//          D3  Green LED (Check)  D4 Red LED (Alert)  D5 Yellow LED (Pause) : 1 = lit
//
//      (The site's annotated ROM listing has the LEDs on D2-D4, lit by a 0. This follows
//      the manual and MAME, see documents/plan.md 3.1.)
//
//      The Z80 runs a scanline's worth of T-states (228) at a time ; a frame is 262 lines,
//      as the TMS9918A's NTSC frame is : lines 0-191 are the picture, the frame flag is set
//      as line 191 ends, then the bottom border, the vertical sync and the top border. Each
//      display line is drawn when the beam has passed it. The chips that are not here yet
//      (documents/plan.md : the printer, option cards) read $FF.
//
//      Interrupts (NABU Technical Manual) : eight lines, each enabled by a bit of the PSG's
//      port A (register 14), go to a priority encoder (an F9318). In priority order :
//
//          0   HCCA receive (port A bit 7)         4-7 option cards J9-J12 (bits 3-0)
//          1   HCCA transmit buffer empty (6)
//          2   keyboard (5)
//          3   VDP frame (4)
//
//      The PSG's port B (register 15) reads the status : bit 0 an interrupt is wanted,
//      bits 1-3 the number of the highest one, bit 4 printer busy, bits 5 and 6 the HCCA's
//      framing and overrun errors. The Z80 is in IM 2, and the vector's low byte is the
//      number x 2. The status is kept up to date whether or not the Z80 has interrupts
//      enabled : the ROM polls it.
//

#include "nabu.h"
#include "nabu_local.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static uint8_t *ram = NULL;                                                         // 64K
#define QUICKLOAD_ADDRESS   (0x140D)                                                    // Where .nabu files go,
#define QUICKLOAD_START     (0x1410)                                                    // and where they start.

static uint8_t control;                                                             // Port $00
static uint8_t intLines;                                                            // Interrupt lines (bit 7 = priority 0)
static uint8_t portB;                                                               // The status the PSG's port B reads
uint64_t nabuTimeCPU,nabuTimeOther,nabuTStates;
static uint32_t frameCount = 0;
static const uint8_t *nabuRom;                                                      // The one that is in it, and
static const uint8_t *smallRom,*largeRom = NULL;                                    // the 4K one, and the 8K one if there is one
static bool useLarge = false;                                                       // Which it is, from the next reset
static const uint8_t *codePages[16];                                                // Where each 4K is read, less its address
static uint8_t irqVector;                                                           // An interrupt's, low byte
static bool breakAtLDHH = true;

// *******************************************************************************************
//
//                                      Memory and I/O
//
// *******************************************************************************************

static inline uint8_t _Read(uint16_t a) { return codePages[a >> 12][a]; }

/**
 * @brief      Show the ROM, or the memory under it. The 8K one has the next 4K too.
 */
static void _MapROM(bool on) {
    codePages[0] = on ? nabuRom : ram;
    if (nabuRom == largeRom) codePages[1] = on ? nabuRom : ram;                     // (Each is read less its address.)
}

void NABUGiveLargeROM(const uint8_t *rom) { largeRom = rom; }
bool NABUHasLargeROM(void) { return largeRom != NULL; }
void NABUSetLargeROM(int on) { useLarge = (on != 0); }
int NABUGetLargeROM(void) { return useLarge && largeRom != NULL; }

static inline void _Write(uint16_t a,uint8_t d) {
    ram[a] = d;
}

/**
 * @brief      Write the control register.
 */
static void _SetControl(uint8_t d) {
    #ifdef DEBUG
    if (((d ^ control) & 0x3B) != 0) LOG("Control $%02X (ROM %s, LEDs %c%c%c) at $%04X",d,(d & 1) ? "off" : "on",
                                        (d & 0x08) ? 'G' : '-',(d & 0x10) ? 'R' : '-',(d & 0x20) ? 'Y' : '-',z80.pc);
    #endif
    control = d;
    _MapROM((d & 1) == 0);
}

/**
 * @brief      The lines that change as time passes (to see if they have).
 */
static inline uint8_t _Ready(void) {
    return (HCCAReceiveReady() ? 1 : 0) | (HCCATransmitEmpty() ? 2 : 0) | (NABUKeyboardReady() ? 4 : 0);
}

/**
 * @brief      Work out the interrupt status (port B), and the Z80's INT line and vector.
 */
static void _UpdateIRQ(void) {
    uint8_t lines = (intLines & 0x0F) | (HCCAReceiveReady() ? 0x80 : 0) | (HCCATransmitEmpty() ? 0x40 : 0) |
                    (NABUKeyboardReady() ? 0x20 : 0) | (TMSInterrupt() ? 0x10 : 0);
    uint8_t wanted = lines & AYGetRegister(14);
    portB &= 0xF0;
    if (wanted != 0) {
        int number = 0;
        while ((wanted & (0x80 >> number)) == 0) number++;                          // The highest priority (bit 7 first).
        portB |= 0x01 | (number << 1);
        irqVector = number << 1;
    }
    Z80SetIRQ(wanted != 0);
}

static uint8_t _In(uint16_t port) {
    switch (port & 0xFF) {
        case 0x80: {                                                                // HCCA (the TR1863) : the byte
            uint8_t b = HCCARead();                                                 // received.
            _UpdateIRQ();
            return b;
        }
        case 0x40:                                                                  // PSG data : port B is the status,
            if (AYSelected() == 15) return portB;                                   // port A (an output) what was
            return AYRead();                                                        // written.
        case 0x41:
            return 0xFF;
        case 0x90: {                                                                // Keyboard 8251A : data (the
            uint8_t b = NABUKeyboardRead(0);                                        // interrupt goes),
            _UpdateIRQ();
            return b;
        }
        case 0x91:                                                                  // and status.
            return NABUKeyboardRead(1);
        case 0xA0:                                                                  // TMS9918A
            return TMSRead(0);
        case 0xA1: {                                                                // (Reading the status clears
            uint8_t status = TMSRead(1);                                            // its interrupt.)
            _UpdateIRQ();
            return status;
        }
    }
    return 0xFF;                                                                    // HCCA, VDP, option cards, nothing.
}

static void _Out(uint16_t port,uint8_t d) {
    switch (port & 0xFF) {
        case 0x00:
            _SetControl(d);break;
        case 0x40:
            AYWrite(d);
            if (AYSelected() == 14) _UpdateIRQ();                                   // The interrupt mask.
            break;
        case 0x41:
            AYSelect(d);break;
        case 0x80:                                                                  // HCCA : send a byte.
            HCCAWrite(d);
            _UpdateIRQ();
            break;
        case 0xA0:case 0xA1:
            TMSWrite(port & 1,d);break;
    }
}

#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_IN(p)           (z80.pc = PC,_In(p))
#define Z80_OUT(p,d)        { z80.pc = PC;_Out(p,d); }                              // (For the log.)
#define Z80_M1(a)           _Read(a)
#define Z80_ACKNOWLEDGE()   (irqVector)
#define Z80_NEXTREG(r,d)    { }                                                     // (The Next's : there is none here.)
#define Z80_RETN()          { }
#define Z80_RETI()          { }
#define Z80_IM()            { }
#define Z80_TRAPS           (0)
#define Z80_PAGES(p)        (codePages[p])                                          // Code is read through pointers
#define Z80_PAGE_SHIFT      (12)
#ifdef CPU_DEBUGGER
#define Z80_LDHH()          { if (breakAtLDHH) Z80_BREAK(); }
#endif
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

// *******************************************************************************************
//
//                                      The debugger
//
// *******************************************************************************************

uint8_t NABUPeek(uint16_t address) {
    return _Read(address);
}

void NABUPoke(uint16_t address,uint8_t data) {
    _Write(address,data);
}

#ifdef CPU_DEBUGGER
/**
 * @brief      The machine's lines on the debugger's screen. (The LEDs are on the NABU's
 *             screen, and the VDP's registers can be seen in its picture.)
 */
static void _DebugInfo(int line,char *buffer) {
    switch (line) {
        case 0:                                                                     // Control port, status (port B)
            sprintf(buffer,"CTL\t%02X\tST\t%02X",control,portB);break;
        case 1:                                                                     // Interrupt mask (port A), VDP status
            sprintf(buffer,"MSK\t%02X\tVD\t%02X",AYGetRegister(14),TMSGetStatus());break;
        case 2:                                                                     // The last byte the keyboard sent,
            sprintf(buffer,"KY\t%02X",NABUKeyboardLast());break;
        case 3:                                                                     // and what is at $0000
            strcpy(buffer,(control & 1) ? "00\tRAM" : "00\tROM");break;
        default:
            buffer[0] = '\0';break;
    }
}

static void _DebugReset(void) {
    NABUReset();
}
#endif

// *******************************************************************************************
//
//                                      Set up
//
// *******************************************************************************************

/**
 * @brief      Set up the NABU.
 *
 * @param[in]  rom  Its ROM, NABU_ROM_SIZE. It is used where it is
 *
 * @return     false if there isn't the memory.
 */
bool NABUInitialise(const uint8_t *rom) {
    smallRom = nabuRom = rom;
    ram = (uint8_t *)malloc(0x10000);                                               // (Internal RAM, if there is room.)
    if (ram == NULL) return false;
    memset(ram,0,0x10000);
    for (int p = 0;p < 16;p++) codePages[p] = ram;
    TMSInitialise();
    NABUDisplayInitialise();
    AYInitialise(SNDGetSampleFrequency(),NABU_CPU_HZ / 2);
    ADPInitialise();
    SNDSetSource(AYRender);
    #ifdef CPU_DEBUGGER
    DBGSetMachine(NABUPeek,_DebugInfo,_DebugReset);
    #endif
    NABUReset();
    return true;
}

/**
 * @brief      Reset : the Z80 and the control register (the ROM is switched in). RAM is
 *             as it was, as on the real machine (the ROM looks for its warm reset marker).
 */
void NABUReset(void) {
    Z80Reset();
    TMSReset();
    AYReset();
    NABUKeyboardReset();
    control = 0;
    nabuRom = (useLarge && largeRom != NULL) ? largeRom : smallRom;
    codePages[1] = ram;_MapROM(true);
    ADPReset();                                                                     // The adaptor starts again,
    HCCAReset();                                                                    // and what it had sent goes.
    intLines = 0;                                                                   // (Option cards : none.)
    portB = 0;
    _UpdateIRQ();
}

// *******************************************************************************************
//
//                                      Running
//
// *******************************************************************************************

static int cyclesOver = 0;                                                          // T-states run past the last line

/**
 * @brief      The display line the beam has just finished on frame line 'line', or -1.
 *             Picture lines 0-191 are display lines 24-215 ; then 24 lines of bottom
 *             border ; the top border is the last 24 lines of the frame.
 */
static int _DisplayRow(int line) {
    if (line < TMS_ACTIVE_LINES + TMS_TOP_BORDER) return line + TMS_TOP_BORDER;
    if (line >= NABU_LINES - TMS_TOP_BORDER) return line - (NABU_LINES - TMS_TOP_BORDER);
    return -1;
}

/**
 * @brief      Run one frame : 262 lines of 228 T-states.
 *
 * @param[in]  draw  false : run it, but don't draw it
 */
void NABURunFrame(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    static bool wasShowing = false;                                                 // Not over the debugger : all
    bool showing = DBGIsShowing();                                                  // drawn again when it goes.
    if (wasShowing && !showing) NABURedrawAll();
    wasShowing = showing;
    NABUSkipDrawing(showing || !draw);
    NABUKeyboardFrame(!showing);
    #else
    NABUSkipDrawing(!draw);
    NABUKeyboardFrame(true);
    #endif
    for (int line = 0;line < NABU_LINES;line++) {
        uint64_t t0 = COMClockMicroseconds();
        while (cyclesOver < NABU_LINE_CYCLES) {
            int done = Z80Execute(NABU_LINE_CYCLES - cyclesOver);
            if (done == 0) break;                                                   // (The debugger : stopped.)
            cyclesOver += done;nabuTStates += done;
        }
        cyclesOver -= NABU_LINE_CYCLES;
        if (cyclesOver < 0) cyclesOver = 0;
        uint64_t t1 = COMClockMicroseconds();
        AYRun(NABU_LINE_CYCLES / 2);                                                // (The PSG's clock is the Z80's / 2.)
        if (line == TMS_ACTIVE_LINES - 1) TMSEndOfPicture();
        uint8_t wasReady = _Ready();
        NABUKeyboardLine();
        HCCARun(NABU_LINE_CYCLES);
        if (line == TMS_ACTIVE_LINES - 1 || wasReady != _Ready()) _UpdateIRQ();
        int row = _DisplayRow(line);
        if (row >= 0) NABUDisplayLine(row);
        nabuTimeCPU += t1 - t0;nabuTimeOther += COMClockMicroseconds() - t1;
    }
    frameCount++;
}

uint32_t NABUGetFrameCount(void) { return frameCount; }
void NABUSetBreak(bool on) { breakAtLDHH = on; }
bool NABUGetBreak(void) { return breakAtLDHH; }

/**
 * @brief      Quickload : a .nabu file (a segment, as the ROM would load it) straight into
 *             RAM, things left as the ROM leaves them once it has loaded segment 000001.
 *             (As MAME's nabupc quickload : the file at 140Dh, the ROM off, the end of RAM
 *             marked A5h 5Ah, the 8251A and PSG set up, interrupts off in IM 2, SP = FFEEh,
 *             and the start at 1410h, as the first 3 bytes are a header.)
 *
 * @param[in]  data  The file
 * @param[in]  size  Its size
 *
 * @return     false if it does not fit (and nothing is changed).
 */
bool NABUQuickload(const uint8_t *data,uint32_t size) {
    if (size <= QUICKLOAD_START - QUICKLOAD_ADDRESS || size > 0xFFFE - QUICKLOAD_ADDRESS) return false;
    NABUReset();
    memcpy(ram + QUICKLOAD_ADDRESS,data,size);
    ram[0xFFFE] = 0xA5;ram[0xFFFF] = 0x5A;                                          // The ROM's "loaded" mark.
    _SetControl(0x03);                                                              // ROM off, video on, LEDs off.
    AYSelect(7);AYWrite(0x7F);                                                      // Tone and noise off, port A out.
    z80.iff1 = z80.iff2 = false;z80.im = 2;
    z80.sp.w = 0xFFEE;z80.pc = QUICKLOAD_START;
    return true;
}

uint8_t NABUGetLEDs(void) {
    return ((control & 0x08) ? NABU_LED_CHECK : 0) | ((control & 0x10) ? NABU_LED_ALERT : 0) | ((control & 0x20) ? NABU_LED_PAUSE : 0);
}

uint8_t NABUGetControl(void) {
    return control;
}

/**
 * @brief      Load a .nabu file from the storage, and run it.
 *
 * @return     false if it isn't there, or can't be.
 */
bool NABUQuickloadFile(const char *name) {
    int32_t h = FSOpen((char *)name);
    if (h < 0) { LOG("Quickload : cannot open %s",name);return false; }
    const uint32_t most = 0x10000;                                                  // (NABUQuickload checks the size.)
    uint8_t *data = malloc(most);
    int32_t size = (data == NULL) ? -1 : FSRead(h,data,most);
    FSClose(h);
    bool ok = size > 0 && NABUQuickload(data,(uint32_t)size);
    if (ok) LOG("Quickload : %s, %d bytes",name,(int)size);
    else LOG("Quickload : %s cannot be loaded (%d bytes)",name,(int)size);
    free(data);
    return ok;
}
