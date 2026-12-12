// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      aytest.c
//      Purpose :   Check the AY-3-8910's tone pitch and envelope.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      At the NABU's PSG clock (1.789772MHz) and a 48kHz output, run as the emulation runs it
//      (a 100th of a second, then those samples taken) :
//
//          A tone of period 254 must be 440Hz (1789772 / (16 x 254) = 440.4), counted by its
//          rising edges over a second.
//          Envelope shape $0D (attack, hold) must rise to the top level and stay there ;
//          shape $09 (decay, hold) must fall to silence and stay there.
//
//      Exit code 0 if all are right.
//

#include <stdio.h>
#include "ay8910_module.h"

#define RATE    (48000)
#define CLOCK   (1789772)

static int16_t out[RATE * 2];

static void _Set(int r,int v) { AYSelect(r);AYWrite(v); }

/**
 * @brief      Run for 'hundredths' of a second, into out[].
 */
static int _Run(int hundredths) {
    int frames = 0;
    for (int k = 0;k < hundredths;k++) {
        AYRun(CLOCK / 100);
        AYRender(out + frames * 2,RATE / 100);
        frames += RATE / 100;
    }
    return frames;
}

int main(void) {
    bool ok = true;
    AYInitialise(RATE,CLOCK);
    _Set(0,254);_Set(1,0);_Set(7,0x3E);_Set(8,15);                                 // Tone A only, level 15
    int frames = _Run(100),edges = 0,top = 0;
    for (int i = 0;i < frames;i++) if (out[i * 2] > top) top = out[i * 2];
    for (int i = 1;i < frames;i++) if (out[i * 2 - 2] < top / 2 && out[i * 2] >= top / 2) edges++;
    bool good = edges >= 439 && edges <= 441;
    printf("Tone period 254 : %d Hz : %s\n",edges,good ? "OK" : "WRONG");ok &= good;

    for (int shape = 0x0D;shape >= 0x09;shape -= 4) {                               // $0D up and hold, $09 down and hold
        AYReset();
        _Set(7,0x3F);                                                               // Tone and noise off : the level is heard
        _Set(8,0x10);_Set(11,0x40);_Set(12,0);_Set(13,shape);                       // A cycle is 256 x 64 clocks (9ms)
        frames = _Run(5);
        int last = out[(frames - 1) * 2];
        good = (shape == 0x0D) ? (last > 10000) : (last == 0);
        printf("Envelope $%02X : ends at %d : %s\n",shape,last,good ? "OK" : "WRONG");ok &= good;
    }
    return ok ? 0 : 1;
}
