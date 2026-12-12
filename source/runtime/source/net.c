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
//      HTTP(S) GET is libcurl's, and the clock is the PC's.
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

// *******************************************************************************************
//
//                                  HTTP(S) GET, with libcurl
//
// *******************************************************************************************

#include <stdlib.h>
#include <curl/curl.h>
#include <time.h>

typedef struct _body {
    uint8_t *data;
    uint32_t size;
    bool failed;
} BODY;

static size_t _Received(char *data,size_t size,size_t count,void *user) {
    BODY *b = (BODY *)user;
    size_t n = size * count;
    uint8_t *bigger = realloc(b->data,b->size + n);
    if (bigger == NULL) { b->failed = true;return 0; }
    memcpy(bigger + b->size,data,n);
    b->data = bigger;b->size += n;
    return n;
}

bool NETHttpGet(const char *url,uint8_t **data,uint32_t *size,int *status) {
    static bool started = false;
    if (!started) { curl_global_init(CURL_GLOBAL_DEFAULT);started = true; }
    BODY body = { NULL,0,false };
    *data = NULL;*size = 0;*status = 0;
    CURL *curl = curl_easy_init();
    if (curl == NULL) return false;
    curl_easy_setopt(curl,CURLOPT_URL,url);
    curl_easy_setopt(curl,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(curl,CURLOPT_MAXREDIRS,5L);
    curl_easy_setopt(curl,CURLOPT_TIMEOUT,30L);
    curl_easy_setopt(curl,CURLOPT_NOSIGNAL,1L);                                     // (In a thread.)
    curl_easy_setopt(curl,CURLOPT_WRITEFUNCTION,_Received);
    curl_easy_setopt(curl,CURLOPT_WRITEDATA,&body);
    CURLcode err = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&code);
    curl_easy_cleanup(curl);
    *status = (int)code;
    if (err != CURLE_OK || body.failed) {
        free(body.data);
        LOG("HTTP : %s failed (%s)",url,curl_easy_strerror(err));
        return false;
    }
    *data = body.data;*size = body.size;
    return true;
}

bool NETTimeIsSet(void) {
    return true;
}
