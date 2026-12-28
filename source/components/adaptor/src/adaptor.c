// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor.c
//      Purpose :   The built-in network adaptor : its task, and the boot protocol
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It runs in its own task, and sees only the HCCA's bytes (documents/plan.md 3.4, and
//      MAME's adapter.cpp, which this follows) :
//
//          NABU sends                          Adaptor replies
//          83h                                 10h 06h E4h                     (here ?)
//          82h, 01h                            10h 06h, 1Fh, 10h E1h           (status)
//          81h, two bytes                      10h 06h, E4h                    (set status)
//          85h, channel low, high              10h 06h, E4h                    (channel)
//          84h, packet, segment low, mid, high 10h 06h, E4h, 91h (have it) or 90h
//            then, after 91h, the NABU sends 10h 06h, and gets the packet with each
//            10h sent twice, then 10h E1h. (If the packet is not there : 10h 06h E4h.)
//            After 90h, the NABU also sends 10h 06h, which is read here. (MAME's adaptor
//            does not, so it sees them as commands : nabunetwork.com's adaptor does.)
//
//      The status byte : 9Fh would ask the NABU to prompt for a channel code ; 1Fh does not.
//
//      Everything else is RetroNET (documents/adaptor.md) : A3h-B6h and DCh-DDh the file
//      store, D0h-D8h TCP, BAh adaptor control, DAh-DBh the printer, DEh-DFh CP/M drives.
//
//      The task reads a command's bytes one after another, waiting for each (ADPGet). When
//      the NABU is reset, waiting stops : the task goes back to the top (longjmp), closing
//      the files and connections RetroNET had open, as the real adaptor does.
//

#include "adaptor_local.h"
#include <setjmp.h>

static uint32_t lastSegment;
static volatile bool resetRequest = false;
static jmp_buf resetJump;
static ADPPACKET packet;

// *******************************************************************************************
//
//                                  Bytes to and from the NABU
//
// *******************************************************************************************

/**
 * @brief      Wait for a byte from the NABU.
 */
uint8_t ADPGet(void) {
    int b;
    while ((b = HCCAAdaptorRead()) < 0) {
        if (resetRequest) longjmp(resetJump,1);
        ADPSleep(1);
    }
    return b;
}

uint16_t ADPGet16(void) {
    uint16_t n = ADPGet();
    return n | (ADPGet() << 8);
}

uint32_t ADPGet32(void) {
    uint32_t n = ADPGet16();
    return n | ((uint32_t)ADPGet16() << 16);
}

/**
 * @brief      Get a string : a length byte, then the characters.
 *
 * @param      buffer  Where it goes, with a '\0' after it (cut short if it does not fit)
 * @param[in]  size    The buffer's size
 *
 * @return     Its length, as stored.
 */
int ADPGetString(char *buffer,int size) {
    int length = ADPGet(),stored = 0;
    for (int i = 0;i < length;i++) {
        uint8_t c = ADPGet();
        if (stored < size - 1) buffer[stored++] = c;
    }
    buffer[stored] = '\0';
    return stored;
}

/**
 * @brief      Send a byte to the NABU, waiting while the ring is full.
 */
void ADPSend(uint8_t b) {
    while (!HCCAAdaptorWrite(b)) {
        if (resetRequest) longjmp(resetJump,1);
        ADPSleep(1);
    }
}

void ADPSend16(uint16_t n) { ADPSend(n & 0xFF);ADPSend(n >> 8); }
void ADPSend32(uint32_t n) { ADPSend16(n & 0xFFFF);ADPSend16(n >> 16); }

void ADPSendBlock(const uint8_t *data,int size) {
    while (size-- > 0) ADPSend(*data++);
}

/**
 * @brief      Send a string : its length (a byte, cut to the most allowed), then its characters.
 */
void ADPSendString(const char *s,int most) {
    int n = (s == NULL) ? 0 : strlen(s);
    if (n > most) n = most;
    ADPSend(n);ADPSendBlock((const uint8_t *)s,n);
}

// *******************************************************************************************
//
//                                      The boot protocol
//
// *******************************************************************************************

static void _Send2(uint8_t a,uint8_t b) { ADPSend(a);ADPSend(b); }

/**
 * @brief      Read the NABU's 10h 06h.
 *
 * @return     false (logged) if it sent something else.
 */
static bool _Acknowledged(void) {
    uint8_t a = ADPGet(),b = (a == 0x10) ? ADPGet() : 0;
    if (a == 0x10 && b == 0x06) return true;
    LOG("Adaptor : expected $10 $06, got $%02X $%02X",a,b);
    return false;
}

/**
 * @brief      84h : a packet of a segment.
 */
static void _Segment(void) {
    _Send2(0x10,0x06);
    uint8_t packetWanted = ADPGet();
    uint32_t segment = ADPGet();
    segment |= ADPGet() << 8;
    segment |= (uint32_t)ADPGet() << 16;
    lastSegment = segment;
    ADPSend(0xE4);
    if (!ADPSegmentExists(segment)) {
        LOG("Adaptor : segment %06X not found",(unsigned)segment);
        ADPSend(0x90);
        _Acknowledged();
        return;
    }
    if (segment != ADP_TIME_SEGMENT && packetWanted == 0)                           // (One line a segment.)
        LOG("Adaptor : segment %06X",(unsigned)segment);
    ADPSend(0x91);
    if (!_Acknowledged()) return;
    if (!ADPGetPacket(segment,packetWanted,&packet)) {
        LOG("Adaptor : segment %06X has no packet %d",(unsigned)segment,packetWanted);
        _Send2(0x10,0x06);ADPSend(0xE4);
        return;
    }
    for (int i = 0;i < packet.size;i++) {
        if (packet.data[i] == 0x10) ADPSend(0x10);
        ADPSend(packet.data[i]);
    }
    _Send2(0x10,0xE1);
}

/**
 * @brief      A command from the NABU.
 */
static void _Command(uint8_t c) {
    switch (c) {
        case 0x83:                                                                  // Here ?
            ADPNHACPReset();                                                        // (It is starting.)
            _Send2(0x10,0x06);ADPSend(0xE4);break;
        case 0x82:                                                                  // Status
            _Send2(0x10,0x06);
            if (ADPGet() == 0x01) ADPSend(0x1F);
            _Send2(0x10,0xE1);
            break;
        case 0x81:                                                                  // Set status
            _Send2(0x10,0x06);ADPGet();ADPGet();ADPSend(0xE4);break;
        case 0x85: {                                                                // Channel
            _Send2(0x10,0x06);
            uint16_t channel = ADPGet16();
            ADPSend(0xE4);
            LOG("Adaptor : channel %04X",channel);
            break;
        }
        case 0x84:
            _Segment();break;
        default:
            if (!ADPRetroNET(c)) LOG("Adaptor : command $%02X not known",c);
            break;
    }
}

/**
 * @brief      The adaptor's task.
 */
static void _Task(void) {
    ADPRetroNETInitialise();
    setjmp(resetJump);                                                              // Back here on a reset.
    if (resetRequest) {
        HCCAAdaptorClear();
        ADPRetroNETReset();
        resetRequest = false;
    }
    while (true) {
        int b = HCCAAdaptorRead();
        if (b >= 0) _Command(b);
        else {
            if (resetRequest) longjmp(resetJump,1);
            ADPRetroNETIdle();
            ADPSleep(1);
        }
    }
}

void ADPInitialise(void) {
    ADPStartTask(ADPIsExternal() ? ADPExternalTask : _Task);
}

void ADPReset(void) {
    resetRequest = true;
}

uint32_t ADPGetLastSegment(void) {
    return lastSegment;
}
