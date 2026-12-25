// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80test.c
//      Purpose :   Run a CP/M Z80 test program (ZEXDOC, ZEXALL) on the library's Z80.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      z80test -ldhh : checks the LD H,H debug break (built with CPU_DEBUGGER : it must stop
//      after the LD H,H, with PC on the next instruction ; turned off it must not).
//
//      z80test [-q] <program.com> : the program is loaded at $0100 in 64K of RAM and run. The two
//      BDOS calls the exercisers use (CALL 5 with C = 2, print E ; C = 9, print the string
//      at DE up to '$') are done here ; a jump to 0 ends it. The output is printed (with -q,
//      only the lines with "ERROR" in them, and the result), and the
//      exit code is 0 only if it printed no "ERROR".
//
//      It is built on the PC, with the debugger left out (as on the board), by
//      "make" in this directory, which also downloads the two exercisers.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "z80_module.h"

static uint8_t ram[0x10000];

#define Z80_READ(a)     ram[a]
#define Z80_FETCH(a)    ram[a]
#define Z80_WRITE(a,d)  ram[a] = (d)
#define Z80_IN(p)       (0xFF)
#define Z80_OUT(p,d)    {}
#define Z80_M1(a)       ram[a]
#define Z80_ACKNOWLEDGE() (0xFF)
#define Z80_NEXTREG(r,d) { }
#define Z80_RETN()      { }
#define Z80_RETI()      { }
#define Z80_IM()        { }
#define Z80_TRAPS       (0)
#ifdef CPU_DEBUGGER
static bool breakOn = false;
#define Z80_LDHH()      { if (breakOn) Z80_BREAK(); }
#endif
#include "z80_execute.h"

int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }

/**
 * @brief      The LD H,H break : on, it stops after it ; off, it runs on.
 */
static int _TestLDHH(void) {
    #ifndef CPU_DEBUGGER
    printf("-ldhh needs a build with CPU_DEBUGGER\n");
    return 2;
    #else
    static const uint8_t code[] = { 0x00,0x64,0x00,0x76 };                         // NOP ; LD H,H ; NOP ; HALT
    bool ok = true;
    for (int on = 1;on >= 0;on--) {
        memset(ram,0,sizeof(ram));memcpy(ram,code,sizeof(code));
        Z80Reset();breakOn = on;
        Z80ExecuteInstructions(100);
        bool stopped = z80.breakHit;
        uint16_t pc = z80.pc;
        z80.breakHit = false;
        bool good = on ? (stopped && pc == 0x0002) : (!stopped && z80.halted);
        printf("LD H,H break %s : %s at $%04X : %s\n",on ? "on" : "off",stopped ? "stopped" : "ran on",pc,good ? "OK" : "WRONG");
        ok = ok && good;
    }
    return ok ? 0 : 1;
    #endif
}

int main(int argc,char *argv[]) {
    if (argc == 2 && strcmp(argv[1],"-ldhh") == 0) return _TestLDHH();
    bool quiet = (argc == 3 && strcmp(argv[1],"-q") == 0);
    if (quiet) { argv++;argc--; }
    if (argc != 2) { fprintf(stderr,"z80test [-q] <program.com>\n");return 2; }
    FILE *f = fopen(argv[1],"rb");
    if (f == NULL) { fprintf(stderr,"Can't open %s\n",argv[1]);return 2; }
    size_t n = fread(ram + 0x100,1,0x10000 - 0x100,f);
    fclose(f);
    if (!quiet) printf("%s : %u bytes\n",argv[1],(unsigned)n);
    Z80Reset();
    z80.pc = 0x100;z80.sp.w = 0xF000;
    ram[0x0000] = 0x76;                                                             // (Never run : 0 is caught.)
    ram[0x0005] = 0xC9;                                                             // BDOS : RET (caught first).
    ram[0x0006] = 0x00;ram[0x0007] = 0xF0;                                          // Top of the TPA, for the stack.
    char line[256];int linePos = 0;bool failed = false;
    while (z80.pc != 0x0000) {
        if (z80.pc == 0x0005) {
            uint8_t c = z80.bc.b.l;
            if (c == 2 || c == 9) {
                uint16_t a = z80.de.w;
                int count = 0;
                while (count++ < 1000) {
                    char ch = (c == 2) ? (char)z80.de.b.l : (char)ram[a++];
                    if (c == 9 && ch == '$') break;
                    if (!quiet) { putchar(ch);fflush(stdout); }
                    if (ch == '\n') {
                        line[linePos] = '\0';
                        if (strstr(line,"ERROR")) { failed = true;if (quiet) printf("%s\n",line); }
                        linePos = 0;
                    }
                    else if (linePos < 255) line[linePos++] = ch;
                    if (c == 2) break;
                }
            }
        }
        Z80ExecuteInstructions(1);
    }
    line[linePos] = '\0';if (strstr(line,"ERROR")) failed = true;
    printf("%s%s : %s (%llu T-states)\n",quiet ? "" : "\n",argv[1],failed ? "FAILED" : "passed",(unsigned long long)z80.totalCycles);
    return failed ? 1 : 0;
}
