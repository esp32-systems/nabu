// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_local.h
//      Purpose :   The built-in network adaptor : shared inside the part
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "nabu.h"
#include "adaptor_module.h"
#include "hcca_module.h"

#define ADP_PACKET_MAX      (16 + 991 + 2)                                          // Header, data, CRC
#define ADP_TIME_SEGMENT    (0x7FFFFF)

typedef struct _packet {
    int size;                                                                       // Bytes in data[], with the CRC.
    uint8_t data[ADP_PACKET_MAX];
} ADPPACKET;

bool ADPSegmentExists(uint32_t segment);                                            // adaptor_segment.c
bool ADPGetPacket(uint32_t segment,int packet,ADPPACKET *p);
uint16_t ADPCRC(const uint8_t *data,int size);

void ADPExternalTask(void);                                                         // adaptor_external.c

void ADPStartTask(void (*task)(void));                                              // adaptor_task.c
void ADPSleep(int ms);
