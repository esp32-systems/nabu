// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hcca.c
//      Purpose :   The HCCA : the NABU's TR1863 UART, and the link to the network adaptor
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The TR1863 runs at 111,860 baud, 8N1 : a byte each way every 320 Z80 cycles. Two ring
//      buffers join it to the adaptor, which runs in its own task (on the board, the other
//      core ; on the PC, a thread). Each ring has one writer and one reader, so the indices
//      are enough : each is written by one side only, with release and acquire ordering so
//      the byte is there before the index says it is.
//
//      Received : a byte moves from the ring into the receive register only when a byte's
//      time has passed since the last, and the last has been read : so the NABU sees real
//      speed data, and none is lost (a real TR1863 would overrun : the adaptor waits for the
//      NABU's acknowledgements, so this does not change what programs see).
//
//      Quickly : the next byte is there as soon as the last has been read, and the transmitter is
//      never busy. Nothing is lost, as a byte still waits until the last one has been read.
//
//      Sent : a byte written goes into the ring at once, and the transmitter is busy (not
//      empty) for a byte's time. It is also busy while the ring is full, so none is lost.
//

#include "hcca_module.h"
#include <stdio.h>

//
//      The HCCA log (the PC's -hccalog) : each byte, as it passes, in hex. A line starts
//      "N:" for bytes the NABU sent, "A:" for bytes the adaptor sent, whenever the direction
//      changes (and every 32 bytes).
//
static FILE *logFile = NULL;
static int logDirection = 0,logCount = 0;

void HCCASetLog(const char *fileName) {
    if (logFile != NULL) fclose(logFile);
    logFile = (fileName == NULL) ? NULL : fopen(fileName,"w");
}

static uint8_t lastByte[3];                                                         // The last each way (the debugger)

uint8_t HCCALastByte(bool fromNABU) {
    return lastByte[fromNABU ? 1 : 2];
}

static void _Log(int direction,uint8_t b) {
    lastByte[direction] = b;
    if (logFile == NULL) return;
    if (direction != logDirection || logCount == 32) {
        fprintf(logFile,"%s%c:",logDirection == 0 ? "" : "\n",direction == 1 ? 'N' : 'A');
        logDirection = direction;logCount = 0;
    }
    fprintf(logFile," %02X",b);logCount++;
    fflush(logFile);
}

#define RING_SIZE   (8192)                                                          // A packet, its 10h bytes doubled,
                                                                                    // fits several times.
typedef struct _ring {
    uint8_t data[RING_SIZE];
    volatile uint32_t head,tail;                                                    // Written at head, read at tail.
} RING;

static RING toNabu,toAdaptor;

static uint8_t received;
static bool receivedReady;
static int receiveClock;                                                            // Cycles since the last arrived.
static bool quick = false;                                                          // Bytes come as fast as they are read
static int transmitClock;                                                           // Cycles until the transmitter is empty.

static bool _RingWrite(RING *r,uint8_t b) {
    uint32_t head = __atomic_load_n(&r->head,__ATOMIC_RELAXED);
    uint32_t next = (head + 1) % RING_SIZE;
    if (next == __atomic_load_n(&r->tail,__ATOMIC_ACQUIRE)) return false;
    r->data[head] = b;
    __atomic_store_n(&r->head,next,__ATOMIC_RELEASE);
    return true;
}

static bool _RingIsFull(RING *r) {                                                  // (It can be, if the adaptor is waiting for something.)
    return (__atomic_load_n(&r->head,__ATOMIC_RELAXED) + 1) % RING_SIZE == __atomic_load_n(&r->tail,__ATOMIC_ACQUIRE);
}

static int _RingRead(RING *r) {
    uint32_t tail = __atomic_load_n(&r->tail,__ATOMIC_RELAXED);
    if (tail == __atomic_load_n(&r->head,__ATOMIC_ACQUIRE)) return -1;
    uint8_t b = r->data[tail];
    __atomic_store_n(&r->tail,(tail + 1) % RING_SIZE,__ATOMIC_RELEASE);
    return b;
}

static void _Take(void) {                                                           // The next, if there is one
    int b = _RingRead(&toNabu);
    if (b >= 0) { received = b;receivedReady = true;_Log(2,b); }
}

/**
 * @brief      Reset the TR1863. (What the adaptor has sent and not yet delivered is
 *             dropped ; the emulation is the reader of that ring, so it can.)
 */
void HCCAReset(void) {
    while (_RingRead(&toNabu) >= 0) {}
    received = 0;receivedReady = false;
    receiveClock = HCCA_BYTE_CYCLES;transmitClock = 0;
}

void HCCARun(int cycles) {
    if (transmitClock > 0) transmitClock -= cycles;
    receiveClock += cycles;
    if (quick) { transmitClock = 0;if (!receivedReady) _Take(); }
    if (receiveClock >= HCCA_BYTE_CYCLES) {
        if (!receivedReady) {
            int b = _RingRead(&toNabu);
            if (b >= 0) { received = b;receivedReady = true;receiveClock -= HCCA_BYTE_CYCLES;_Log(2,b); }
        }
        if (receiveClock > HCCA_BYTE_CYCLES) receiveClock = HCCA_BYTE_CYCLES;      // (Idle time does not save up.)
    }
}

uint8_t HCCARead(void) {
    const uint8_t b = received;
    receivedReady = false;
    if (quick) _Take();
    return b;
}

void HCCASetQuick(int on) { quick = (on != 0); }
int HCCAGetQuick(void) { return quick; }

void HCCAWrite(uint8_t byte) {
    _Log(1,byte);
    _RingWrite(&toAdaptor,byte);
    transmitClock = quick ? 0 : HCCA_BYTE_CYCLES;
}

bool HCCAReceiveReady(void) { return receivedReady; }
bool HCCATransmitEmpty(void) { return transmitClock <= 0 && !_RingIsFull(&toAdaptor); }

int HCCAAdaptorRead(void) { return _RingRead(&toAdaptor); }
bool HCCAAdaptorWrite(uint8_t byte) { return _RingWrite(&toNabu,byte); }
void HCCAAdaptorClear(void) { while (_RingRead(&toAdaptor) >= 0) {} }
