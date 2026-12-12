// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor.c
//      Purpose :   The built-in network adaptor : the boot protocol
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
//      (The menu, in phase 11, can choose.) A byte it does not expect is logged, as is each
//      segment asked for, so the log shows what a program wants next.
//

#include "adaptor_local.h"

typedef enum { IDLE,SET_STATUS,GET_STATUS,CHANNEL,SEGMENT_REQUEST,SEND_WAIT,NOT_FOUND_WAIT } STATE;

static STATE state = IDLE;
static int count;                                                                   // Bytes of this command so far.
static uint8_t packetWanted;
static uint32_t segmentWanted,lastSegment;
static uint16_t channel;
static volatile bool resetRequest = false;
static ADPPACKET packet;

/**
 * @brief      Send a byte to the NABU, waiting while the ring is full. (Not if the NABU
 *             has been reset meanwhile.)
 */
static void _Send(uint8_t b) {
    while (!resetRequest && !HCCAAdaptorWrite(b)) ADPSleep(1);
}

static void _Send2(uint8_t a,uint8_t b) { _Send(a);_Send(b); }

/**
 * @brief      Send the packet asked for, 10h bytes doubled, then 10h E1h.
 */
static void _SendPacket(void) {
    if (!ADPGetPacket(segmentWanted,packetWanted,&packet)) {
        LOG("Adaptor : segment %06X has no packet %d",(unsigned)segmentWanted,packetWanted);
        _Send2(0x10,0x06);_Send(0xE4);
        return;
    }
    for (int i = 0;i < packet.size && !resetRequest;i++) {
        if (packet.data[i] == 0x10) _Send(0x10);
        _Send(packet.data[i]);
    }
    _Send2(0x10,0xE1);
}

/**
 * @brief      A byte from the NABU.
 */
static void _Received(uint8_t b) {
    switch (state) {
        case IDLE:
            count = 0;
            switch (b) {
                case 0x83: _Send2(0x10,0x06);_Send(0xE4);break;
                case 0x82: _Send2(0x10,0x06);state = GET_STATUS;break;
                case 0x81: _Send2(0x10,0x06);state = SET_STATUS;break;
                case 0x85: _Send2(0x10,0x06);state = CHANNEL;break;
                case 0x84: _Send2(0x10,0x06);state = SEGMENT_REQUEST;break;
                default:
                    LOG("Adaptor : command $%02X not known",b);
                    break;
            }
            break;
        case GET_STATUS:
            if (b == 0x01) _Send(0x1F);
            _Send2(0x10,0xE1);
            state = IDLE;
            break;
        case SET_STATUS:
            if (++count == 2) { _Send(0xE4);state = IDLE; }
            break;
        case CHANNEL:
            if (count++ == 0) channel = b;
            else {
                channel |= b << 8;
                _Send(0xE4);
                LOG("Adaptor : channel %04X",channel);
                state = IDLE;
            }
            break;
        case SEGMENT_REQUEST:
            switch (count++) {
                case 0: packetWanted = b;break;
                case 1: segmentWanted = b;break;
                case 2: segmentWanted |= b << 8;break;
                case 3:
                    segmentWanted |= (uint32_t)b << 16;
                    lastSegment = segmentWanted;
                    _Send(0xE4);
                    if (ADPSegmentExists(segmentWanted)) {
                        if (segmentWanted != ADP_TIME_SEGMENT && packetWanted == 0)          // (One line a segment.)
                            LOG("Adaptor : segment %06X",(unsigned)segmentWanted);
                        _Send(0x91);
                        state = SEND_WAIT;count = 0;
                    } else {
                        LOG("Adaptor : segment %06X not found",(unsigned)segmentWanted);
                        _Send(0x90);
                        state = NOT_FOUND_WAIT;count = 0;
                    }
                    break;
            }
            break;
        case NOT_FOUND_WAIT:                                                        // The NABU's 10h 06h after a 90h.
            if (b != (count == 0 ? 0x10 : 0x06)) { state = IDLE;_Received(b);break; }
            if (++count == 2) state = IDLE;
            break;
        case SEND_WAIT:                                                             // The NABU's 10h 06h, then the packet.
            if (b != (count == 0 ? 0x10 : 0x06)) {
                LOG("Adaptor : expected $%02X, got $%02X",count == 0 ? 0x10 : 0x06,b);
                state = IDLE;
                break;
            }
            if (++count == 2) { _SendPacket();state = IDLE; }
            break;
    }
}

/**
 * @brief      The adaptor's task.
 */
static void _Task(void) {
    while (true) {
        if (resetRequest) {
            HCCAAdaptorClear();
            state = IDLE;
            resetRequest = false;
        }
        int b = HCCAAdaptorRead();
        if (b < 0) ADPSleep(1);
        else _Received(b);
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
