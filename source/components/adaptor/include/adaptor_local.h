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
#include "storage_module.h"
#include "network_module.h"
#include <ctype.h>
#include <strings.h>

#define ADP_PACKET_MAX      (16 + 991 + 2)                                          // Header, data, CRC
#define ADP_TIME_SEGMENT    (0x7FFFFF)

typedef struct _packet {
    int size;                                                                       // Bytes in data[], with the CRC.
    uint8_t data[ADP_PACKET_MAX];
} ADPPACKET;

bool ADPSegmentExists(uint32_t segment);                                            // adaptor_segment.c
bool ADPGetPacket(uint32_t segment,int packet,ADPPACKET *p);
uint16_t ADPCRC(const uint8_t *data,int size);

uint8_t ADPGet(void);                                                               // adaptor.c : bytes to and from the NABU
uint16_t ADPGet16(void);                                                            // (little endian)
uint32_t ADPGet32(void);
int ADPGetString(char *buffer,int size);
void ADPSend(uint8_t b);
void ADPSend16(uint16_t n);
void ADPSend32(uint32_t n);
void ADPSendBlock(const uint8_t *data,int size);
void ADPSendString(const char *s,int most);

void ADPRetroNETInitialise(void);                                                   // adaptor_retronet.c
void ADPRetroNETReset(void);
void ADPRetroNETIdle(void);
bool ADPRetroNET(uint8_t command);

bool ADPFileCommand(uint8_t command);                                               // adaptor_files.c
void ADPFileReset(void);
void ADPFileIdle(void);
void ADPFileFlush(void);                                                            // Write out what has changed
bool ADPIsURL(const char *name);
bool ADPFilePath(const char *name,char *path,int size);                             // false if it isn't allowed
void ADPMakeDirectories(const char *path);                                          // Those that the file goes in
bool ADPFileMatch(const char *pattern,const char *name);

bool ADPNHACPCommand(uint8_t command);                                              // adaptor_nhacp.c
void ADPNHACPReset(void);

bool ADPTCPCommand(uint8_t command);                                                // adaptor_tcp.c
void ADPTCPReset(void);
void ADPTCPIdle(void);
int ADPFindAddress(const char *host,char *address,int size);                        // 0, or -1 if it isn't known

bool ADPControlCommand(uint8_t command);                                            // adaptor_control.c
bool ADPWeatherCommand(uint8_t sub);                                                // adaptor_weather.c
void ADPSettingsChanged(void);                                                      // adaptor_retronet.c
bool ADPMultiplayerCommand(uint8_t command);                                        // adaptor_multiplayer.c
bool ADPSpeechCommand(uint8_t command);                                             // adaptor_speech.c

uint8_t *ADPScratch(void);                                                          // adaptor_retronet.c : 64K to use
#define ADP_SCRATCH_SIZE    (65536)

bool ADPNetworkIsUp(void);                                                          // adaptor_http.c
bool ADPHttpAsk(const char *url,uint8_t **data,uint32_t *size);                     // (*data is NULL if there is no such page.)
bool ADPHttpGet(const char *url,uint8_t **data,uint32_t *size);

typedef enum { JSON_OBJECT,JSON_ARRAY,JSON_STRING,JSON_ATOM } JSONTYPE;            // adaptor_json.c

typedef struct _jsonnode {
    JSONTYPE type;
    char *key;                                                                      // In an object, or NULL.
    char *text;                                                                     // A string, or an atom's text.
    struct _jsonnode *child,*next;
} JSONNODE;

JSONNODE *JSONParse(const char *text);
void JSONFree(JSONNODE *n);
JSONNODE *JSONGet(JSONNODE *n,const char *key);
const char *JSONText(JSONNODE *n,const char *key);

void ADPExternalTask(void);                                                         // adaptor_external.c

void ADPStartTask(void (*task)(void));                                              // adaptor_task.c
void ADPSleep(int ms);
