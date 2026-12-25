// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_multiplayer.c
//      Purpose :   RetroNET multiplayer (EFh) and plugins (F2h) : "offline", "not found"
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The NABU's side of both is in DJ Sures' NABU-LIB (RetroNET-Multiplayer.h and
//      RetroNET-Plugin.h), written down in documents/adaptor.md. nabu.ca's multiplayer
//      server protocol is not published, so there is no server here : every multiplayer
//      request has its arguments read and gets its published reply, with the result
//      "offline" (02h) and zeros. The plugin manager (plugin 0) says no plugin is found.
//
//      The adaptor's version (BAh 16h) is new enough that programs send these, and they
//      wait for ever for a reply, so each one must be answered in full.
//

#include "adaptor_local.h"

#define MP_ERR_OFFLINE      (0x02)
#define PL_ERR_NOT_FOUND    (0x01)

static const char *lastError = "This emulator has no multiplayer server";

static void _Skip(int n) {
    while (n-- > 0) ADPGet();
}

static void _SkipString(void) {                                                    // A length, then the characters
    _Skip(ADPGet());
}

static void _Zeros(int n) {
    while (n-- > 0) ADPSend(0);
}

static void _Offline(void) {
    ADPSend(MP_ERR_OFFLINE);
}

/**
 * @brief      A multiplayer request : EFh, then a sub-command.
 */
static void _Multiplayer(void) {
    uint8_t sub = ADPGet();
    int n;
    switch (sub) {
        case 0x00:                                                                  // Init : game id, library version
            _Skip(3);
            LOG("Adaptor : multiplayer asked for : offline");
            _Offline();_Zeros(1+1+2);break;                                         // Protocol, max players, max packet
        case 0x01:                                                                  // Shutdown
            _Offline();break;
        case 0x02:                                                                  // Player name
            _Zeros(16);break;
        case 0x03:                                                                  // Last error : 64 bytes
            n = strlen(lastError);
            ADPSendBlock((const uint8_t *)lastError,n);_Zeros(64-n);break;

        case 0x10:                                                                  // List sessions : filter
            _Skip(1);_Offline();_Zeros(1);break;
        case 0x11:                                                                  // Session info : index
            _Skip(1);_Zeros(128);break;
        case 0x12:                                                                  // Session info : id
            _Skip(2);_Zeros(128);break;

        case 0x20:                                                                  // Create
            _Skip(1+1+5);_SkipString();_SkipString();_SkipString();
            _Offline();_Zeros(2+1);break;
        case 0x21:                                                                  // Join
            _Skip(2+5);_SkipString();
            _Offline();_Zeros(1);break;
        case 0x22:                                                                  // Quick join
            _Skip(1+1);_SkipString();
            _Offline();_Zeros(2+1+1);break;
        case 0x23:                                                                  // Leave
            _Offline();break;

        case 0x30:                                                                  // Status : state "none"
            _Zeros(12);break;
        case 0x31:                                                                  // Player : id
            _Skip(1);_Zeros(32);break;
        case 0x32:                                                                  // Ready
            _Skip(1);_Offline();break;
        case 0x33:                                                                  // Player data
            _Skip(8);_Offline();break;
        case 0x34:                                                                  // Session data : offset, length, bytes
            _Skip(1);_Skip(ADPGet());_Offline();break;
        case 0x35:                                                                  // Session data
            _Zeros(16);break;
        case 0x36:                                                                  // Start
            _Offline();break;
        case 0x37:                                                                  // Start info
            _Zeros(12);break;
        case 0x38:                                                                  // End : winners, flags
            _Skip(3);_Offline();break;
        case 0x39:                                                                  // Kick, lock, set host
        case 0x3A:
        case 0x3B:
            _Skip(1);_Offline();break;

        case 0x40:                                                                  // Send : target, channel, length, bytes
            _Skip(2);_Skip(ADPGet16());_Offline();break;
        case 0x41:                                                                  // Receive : most : nothing waiting
            _Skip(2);_Zeros(2);break;
        case 0x42:                                                                  // Peek
            _Zeros(2+1+1);break;
        case 0x43:                                                                  // Flush
            _Offline();break;
        case 0x44:                                                                  // Send and receive
            _Skip(2);_Skip(ADPGet16());_Skip(2);
            _Offline();_Zeros(2);break;

        case 0x50:                                                                  // Chat send
            _SkipString();_Offline();break;
        case 0x51:                                                                  // Chat receive : none
            _Zeros(1);break;

        case 0x60:                                                                  // Time
            _Zeros(4);break;
        case 0x61:                                                                  // Ping
            _Zeros(2);break;

        case 0x70:                                                                  // Score
            _Skip(4);_Offline();break;
        case 0x71:                                                                  // Status text
            _SkipString();_Offline();break;
        case 0x72:                                                                  // Submit a score : board, score, name
            _Skip(1+4);_SkipString();_Offline();_Zeros(2);break;
        case 0x73:                                                                  // Leaderboard count : board
            _Skip(1);_Offline();_Zeros(1);break;
        case 0x74:                                                                  // Leaderboard row : board, index
            _Skip(2);_Zeros(24);break;

        case 0x78:                                                                  // Cloud save write : slot, length, bytes
            _Skip(1);_Skip(ADPGet16());_Offline();break;
        case 0x79:                                                                  // Cloud save read : slot, most : empty
            _Skip(1+2);_Zeros(2);break;

        default:
            LOG("Adaptor : multiplayer command $EF $%02X not known",sub);
            break;
    }
}

/**
 * @brief      A plugin request : F2h, the plugin's id, then its own protocol.
 */
static void _Plugin(void) {
    uint16_t id = ADPGet16();
    if (id != 0) {                                                                  // The real adaptor ignores these too
        LOG("Adaptor : plugin $%04X asked for : there are none",id);
        return;
    }
    uint8_t sub = ADPGet();
    switch (sub) {
        case 0x00:                                                                  // Status : not found, version 0
            ADPGet16();
            ADPSend(PL_ERR_NOT_FOUND);_Zeros(8);break;
        case 0x01:                                                                  // Name : empty
            ADPGet16();
            ADPSend(0);break;
        default:
            LOG("Adaptor : plugin manager command $%02X not known",sub);
            break;
    }
}

/**
 * @brief      A multiplayer or plugin command.
 *
 * @return     false if it is not one.
 */
bool ADPMultiplayerCommand(uint8_t command) {
    switch (command) {
        case 0xEF:
            _Multiplayer();break;
        case 0xF2:
            _Plugin();break;
        default:
            return false;
    }
    return true;
}
