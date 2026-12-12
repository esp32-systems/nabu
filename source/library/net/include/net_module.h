// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      net_module.h
//      Purpose :   The network : wired Ethernet on the board, the PC's own network in the
//                  runtime.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

//
//      The state of the link. On the board it goes STARTING, then LINK_DOWN until a cable
//      is plugged in, then WAITING_IP until DHCP gives an address, then UP. On the PC it is
//      UP as soon as the PC has an address (that is not 127.x.x.x).
//
typedef enum {
    NET_STARTING,                                                                   // Not started, or starting
    NET_FAILED,                                                                     // The hardware would not start
    NET_LINK_DOWN,                                                                  // No cable, or nothing at the other end
    NET_WAITING_IP,                                                                 // Link up, waiting for DHCP
    NET_UP                                                                          // Has an address : ready
} NETSTATE;

APIX void NETInitialise(void);                                                      // Start the network (does not wait).
APIX NETSTATE NETGetState(void);
APIX bool NETIsUp(void);                                                            // Has an address.
APIX uint32_t NETGetAddress(void);                                                  // IPv4 address, a.b.c.d as $aabbccdd, or 0.
APIX void NETDescribe(char *buffer,int size);                                       // One line : e.g. "Ethernet 192.168.1.20"
//
//      HTTP(S) GET : the whole body, following redirects. On success *data is a buffer from
//      malloc (in PSRAM on the board) that the caller frees, and *status the HTTP status
//      (200 ...). False if there was no answer at all. Waits : call it from a task.
//
APIX bool NETHttpGet(const char *url,uint8_t **data,uint32_t *size,int *status);
APIX bool NETTimeIsSet(void);                                                       // The clock is right (SNTP).
