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
//      as the TMS9918A's NTSC frame is. The chips that are not here yet (documents/plan.md,
//      phases 3-7) are stubs in _In() and _Out() : the PSG's registers are kept, and the
//      rest read $FF or as noted.
//

#include "nabu.h"
#include "nabu_local.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static uint8_t *ram = NULL;                                                         // 64K
static uint8_t control;                                                             // Port $00
static uint8_t psgLatch,psgRegister[16];                                            // (Stub until phase 4.)
uint64_t nabuTimeCPU,nabuTimeOther;

// *******************************************************************************************
//
//                                      Memory and I/O
//
// *******************************************************************************************

static inline uint8_t _Read(uint16_t a) {
    if (a < 0x1000 && (control & 0x01) == 0) return nabuRom[a];
    return ram[a];
}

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
}

static uint8_t _In(uint16_t port) {
    switch (port & 0xFF) {
        case 0x40:                                                                  // PSG data (registers 14, 15 are
            return psgRegister[psgLatch & 0x0F];                                    // ports A and B : phase 4).
        case 0x91:                                                                  // Keyboard 8251 status : nothing
            return 0x00;                                                            // received (phase 5).
    }
    return 0xFF;                                                                    // HCCA, VDP, option cards, nothing.
}

static void _Out(uint16_t port,uint8_t d) {
    switch (port & 0xFF) {
        case 0x00:
            _SetControl(d);break;
        case 0x40:
            psgRegister[psgLatch & 0x0F] = d;break;
        case 0x41:
            psgLatch = d;break;
    }
}

#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_IN(p)           _In(p)
#define Z80_OUT(p,d)        _Out(p,d)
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

#ifdef CPU_DEBUGGER
/**
 * @brief      The machine's lines on the debugger's screen.
 */
static void _DebugInfo(int line,char *buffer) {
    switch (line) {
        case 0:
            sprintf(buffer,"CTRL %02X ROM %s",control,(control & 1) ? "OFF" : "ON");break;
        case 1:
            sprintf(buffer,"LEDS %c%c%c PSG MASK %02X",(control & 0x08) ? 'G' : '-',(control & 0x10) ? 'R' : '-',
                                                     (control & 0x20) ? 'Y' : '-',psgRegister[14]);
            break;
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
 * @return     false if there isn't the memory.
 */
bool NABUInitialise(void) {
    ram = (uint8_t *)malloc(0x10000);                                               // (Internal RAM, if there is room.)
    if (ram == NULL) return false;
    memset(ram,0,0x10000);
    #ifdef CPU_DEBUGGER
    DBGSetMachine(NABUPeek,_DebugInfo,_DebugReset);
    z80.ldhhBreak = true;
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
    control = 0;
    psgLatch = 0;
    memset(psgRegister,0,sizeof(psgRegister));
}

// *******************************************************************************************
//
//                                      Running
//
// *******************************************************************************************

static int cyclesOver = 0;                                                          // T-states run past the last line

/**
 * @brief      Run one frame : 262 lines of 228 T-states.
 */
void NABURunFrame(void) {
    uint64_t t0 = COMClockMicroseconds();
    for (int line = 0;line < NABU_LINES;line++) {
        while (cyclesOver < NABU_LINE_CYCLES) {
            int done = Z80Execute(NABU_LINE_CYCLES - cyclesOver);
            if (done == 0) break;                                                   // (The debugger : stopped.)
            cyclesOver += done;
        }
        cyclesOver -= NABU_LINE_CYCLES;
        if (cyclesOver < 0) cyclesOver = 0;
    }
    nabuTimeCPU += COMClockMicroseconds() - t0;
}

uint32_t NABUFrameMicroseconds(void) {
    return (uint32_t)((uint64_t)NABU_LINES * NABU_LINE_CYCLES * 1000000 / NABU_CPU_HZ);
}

uint8_t NABUGetLEDs(void) {
    return ((control & 0x08) ? NABU_LED_CHECK : 0) | ((control & 0x10) ? NABU_LED_ALERT : 0) | ((control & 0x20) ? NABU_LED_PAUSE : 0);
}

uint8_t NABUGetControl(void) {
    return control;
}
