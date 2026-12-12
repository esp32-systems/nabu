// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      net.c
//      Purpose :   The network in the runtime : the PC's own.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The PC is already on its network, so there is nothing to start. The address shown is
//      the one the PC would use to reach the internet : a UDP socket is "connected" to a
//      public address (which sends nothing) and asked its own address. It is looked at
//      again at most every five seconds, so a PC that joins a network later is seen.
//

#include "runtime.h"
#include "net_module.h"
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

static uint32_t address = 0;
static uint32_t lastLook = 0;
static bool started = false;

/**
 * @brief      Find the address the PC reaches the internet from (0 if none).
 */
static uint32_t _FindAddress(void) {
    uint32_t result = 0;
    int s = (int)socket(AF_INET,SOCK_DGRAM,0);
    if (s < 0) return 0;
    struct sockaddr_in remote;
    memset(&remote,0,sizeof(remote));
    remote.sin_family = AF_INET;
    remote.sin_port = htons(53);
    remote.sin_addr.s_addr = htonl(0x08080808);                                    // (8.8.8.8 : nothing is sent.)
    if (connect(s,(struct sockaddr *)&remote,sizeof(remote)) == 0) {
        struct sockaddr_in local;
        socklen_t size = sizeof(local);
        if (getsockname(s,(struct sockaddr *)&local,&size) == 0) {
            result = ntohl(local.sin_addr.s_addr);
            if ((result >> 24) == 127) result = 0;
        }
    }
    #ifdef _WIN32
    closesocket(s);
    #else
    close(s);
    #endif
    return result;
}

/**
 * @brief      Look at the address again, if it has been five seconds.
 */
static void _Refresh(void) {
    uint32_t now = COMClock();
    if (!started || now - lastLook >= 5000) {
        address = _FindAddress();
        lastLook = now;started = true;
    }
}

void NETInitialise(void) {
    #ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2,2),&wsa);
    #endif
    _Refresh();
    if (address != 0) LOG("Network : address %u.%u.%u.%u",(unsigned)(address >> 24),(unsigned)((address >> 16) & 0xFF),(unsigned)((address >> 8) & 0xFF),(unsigned)(address & 0xFF));
    else LOG("Network : the PC has no network address");
}

NETSTATE NETGetState(void) {
    _Refresh();
    return address != 0 ? NET_UP : NET_LINK_DOWN;
}

bool NETIsUp(void) {
    return NETGetState() == NET_UP;
}

uint32_t NETGetAddress(void) {
    _Refresh();
    return address;
}

void NETDescribe(char *buffer,int size) {
    _Refresh();
    uint32_t a = address;
    if (a == 0) snprintf(buffer,size,"PC network : no address");
    else snprintf(buffer,size,"PC network %u.%u.%u.%u",(unsigned)(a >> 24),(unsigned)((a >> 16) & 0xFF),(unsigned)((a >> 8) & 0xFF),(unsigned)(a & 0xFF));
}
