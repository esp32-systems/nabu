// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_segment.c
//      Purpose :   Segments : their packets, from the storage, and the time segment
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As MAME's nabupc network adaptor (src/devices/bus/nabu/adapter.cpp). A packet is a 16
//      byte header, up to 991 bytes of data and a CRC-16 :
//
//          0-2     segment number, high byte first        11      type : 20h, + 81h the first
//          3       packet number                                  packet, + 10h the last
//          4       owner (01h)                            12-13   packet number, low byte first
//          5-8     tier (7Fh FFh FFh FFh)                 14-15   offset of the data in the
//          9-10    7Fh 80h                                        segment, high byte first
//
//      The CRC is CRC-16 CCITT (polynomial 1021h) from FFFFh over the header and data,
//      inverted, high byte first.
//
//      Segments are files in ADP_SEGMENT_DIRECTORY, named by their number in hex :
//
//          XXXXXX.pak      already in packets, each with a 2 byte length (low byte first)
//                          in front (as cloud.nabu.ca's "cycle N raw" files). The CRC is
//                          worked out again, as MAME does.
//          XXXXXX.nabu     the program itself, put into packets here, 991 bytes a packet.
//
//      Each request opens the file and reads just the packet asked for, so no segment is
//      held in memory (the cache comes with the cloud, in phase 8).
//
//      Segment 7FFFFFh is the time : 02h 02h, the day of the week (1-7, Sunday 1), 54h (the
//      year, 1984 : the NABU's software knows no other), month, day, hour, minute, second.
//

#include "adaptor_local.h"
#include <time.h>

/**
 * @brief      CRC-16 CCITT, from FFFFh, inverted at the end.
 */
uint16_t ADPCRC(const uint8_t *data,int size) {
    uint16_t crc = 0xFFFF;
    while (size-- > 0) {
        crc ^= (uint16_t)(*data++) << 8;
        for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
    }
    return crc ^ 0xFFFF;
}

/**
 * @brief      Open a segment's file.
 *
 * @param[in]  segment  The segment number
 * @param[out] isPak    true if it is a .pak, false a .nabu
 *
 * @return     The handle, or < 0 if there is none.
 */
static int32_t _Open(uint32_t segment,bool *isPak) {
    static const char *forms[4] = { "%s/%06X.pak","%s/%06x.pak","%s/%06X.nabu","%s/%06x.nabu" };
    char name[64];
    for (int i = 0;i < 4;i++) {
        snprintf(name,sizeof(name),forms[i],ADP_SEGMENT_DIRECTORY,(unsigned)segment);
        int32_t h = FSOpen(name);
        if (h >= 0) { *isPak = (i < 2);return h; }
    }
    return -1;
}

bool ADPSegmentExists(uint32_t segment) {
    bool isPak;
    if (segment == ADP_TIME_SEGMENT) return true;
    int32_t h = _Open(segment,&isPak);
    if (h < 0) return false;
    FSClose(h);
    return true;
}

/**
 * @brief      Make a packet from part of a program (.nabu, or the time).
 *
 * @param[in]  segment  The segment number
 * @param[in]  packet   The packet number
 * @param[in]  data     This packet's data
 * @param[in]  size     How much (0-991)
 * @param[in]  last     It is the last packet
 * @param[out] p        The packet
 */
static void _MakePacket(uint32_t segment,int packet,const uint8_t *data,int size,bool last,ADPPACKET *p) {
    uint8_t *h = p->data;
    uint32_t offset = (uint32_t)packet * 991;
    h[0] = (segment >> 16) & 0xFF;h[1] = (segment >> 8) & 0xFF;h[2] = segment & 0xFF;
    h[3] = packet;h[4] = 0x01;
    h[5] = 0x7F;h[6] = h[7] = h[8] = 0xFF;
    h[9] = 0x7F;h[10] = 0x80;
    h[11] = 0x20 | (packet == 0 ? 0x81 : 0) | (last ? 0x10 : 0);
    h[12] = packet;h[13] = 0;
    h[14] = (offset >> 8) & 0xFF;h[15] = offset & 0xFF;
    memcpy(h + 16,data,size);
    uint16_t crc = ADPCRC(h,16 + size);
    h[16 + size] = crc >> 8;h[17 + size] = crc & 0xFF;
    p->size = 18 + size;
}

/**
 * @brief      The time segment.
 */
static void _TimePacket(ADPPACKET *p) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    uint8_t d[9] = { 0x02,0x02,t->tm_wday + 1,0x54,t->tm_mon + 1,t->tm_mday,t->tm_hour,t->tm_min,t->tm_sec };
    _MakePacket(ADP_TIME_SEGMENT,0,d,9,true,p);
}

/**
 * @brief      Get a packet of a segment.
 *
 * @param[in]  segment  The segment number
 * @param[in]  packet   The packet number (0 first)
 * @param[out] p        The packet
 *
 * @return     false if there is no such packet.
 */
bool ADPGetPacket(uint32_t segment,int packet,ADPPACKET *p) {
    if (segment == ADP_TIME_SEGMENT) {
        if (packet != 0) return false;
        _TimePacket(p);return true;
    }
    bool isPak,ok = false;
    int32_t h = _Open(segment,&isPak);
    if (h < 0) return false;
    if (isPak) {                                                                    // Walk the length words to it.
        uint32_t position = 0;
        for (int n = 0;n <= packet;n++) {
            uint8_t length[2];
            if (FSSeek(h,position) < 0 || FSRead(h,length,2) != 2) break;
            int size = length[0] | (length[1] << 8);
            if (size < 18 || size > ADP_PACKET_MAX) break;
            if (n == packet) {
                if (FSRead(h,p->data,size) == size) {
                    uint16_t crc = ADPCRC(p->data,size - 2);
                    p->data[size - 2] = crc >> 8;p->data[size - 1] = crc & 0xFF;
                    p->size = size;ok = true;
                }
                break;
            }
            position += 2 + size;
        }
    } else {                                                                        // .nabu : 991 bytes a packet.
        uint8_t data[991 + 1];
        uint32_t offset = (uint32_t)packet * 991;
        if (FSSeek(h,offset) >= 0) {
            int32_t got = FSRead(h,data,992);                                       // (One more : is there more ?)
            if (got > 0 || (got == 0 && packet == 0)) {
                if (got < 0) got = 0;
                int size = got > 991 ? 991 : got;
                _MakePacket(segment,packet,data,size,got <= 991,p);
                ok = true;
            }
        }
    }
    FSClose(h);
    return ok;
}
