// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_external.c
//      Purpose :   An external adaptor, over TCP (the PC only : a test reference)
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      With -adaptor host:port the HCCA's bytes go unchanged to a real Internet Adapter or
//      nabud listening there (as MAME's -bitb socket.127.0.0.1:5816), and its bytes come
//      back : so the built-in adaptor can be compared with it (documents/plan.md 5.2). It
//      connects again if the connection goes.
//

#include "adaptor_local.h"

#ifdef RUNTIME

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET SOCKETHANDLE;
#define NOSOCKET INVALID_SOCKET
#define CLOSESOCKET closesocket
#else
#include <sys/socket.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef int SOCKETHANDLE;
#define NOSOCKET (-1)
#define CLOSESOCKET close
#endif

static char host[128];
static char port[16];
static bool external = false;

/**
 * @brief      Use an external adaptor.
 *
 * @param[in]  hostPort  "host:port"
 *
 * @return     false if it is not host:port.
 */
bool ADPSetExternal(const char *hostPort) {
    const char *colon = strrchr(hostPort,':');
    if (colon == NULL || colon == hostPort || colon - hostPort >= (int)sizeof(host) || strlen(colon + 1) >= sizeof(port)) return false;
    memcpy(host,hostPort,colon - hostPort);host[colon - hostPort] = '\0';
    strcpy(port,colon + 1);
    external = true;
    return true;
}

bool ADPIsExternal(void) {
    return external;
}

static SOCKETHANDLE _Connect(void) {
    struct addrinfo hints,*result;
    memset(&hints,0,sizeof(hints));
    hints.ai_family = AF_UNSPEC;hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host,port,&hints,&result) != 0) return NOSOCKET;
    SOCKETHANDLE s = NOSOCKET;
    for (struct addrinfo *a = result;a != NULL && s == NOSOCKET;a = a->ai_next) {
        s = socket(a->ai_family,a->ai_socktype,a->ai_protocol);
        if (s == NOSOCKET) continue;
        if (connect(s,a->ai_addr,(int)a->ai_addrlen) != 0) { CLOSESOCKET(s);s = NOSOCKET; }
    }
    freeaddrinfo(result);
    if (s != NOSOCKET) {
        int one = 1;
        setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(const char *)&one,sizeof(one));
        #ifdef _WIN32
        u_long nb = 1;ioctlsocket(s,FIONBIO,&nb);
        #else
        fcntl(s,F_SETFL,fcntl(s,F_GETFL,0) | O_NONBLOCK);
        #endif
    }
    return s;
}

/**
 * @brief      The adaptor's task, when it is external : pass bytes both ways.
 */
void ADPExternalTask(void) {
    SOCKETHANDLE s = NOSOCKET;
    uint8_t buffer[256];
    int pending = -1;                                                               // A byte not yet given to the NABU.
    while (true) {
        if (s == NOSOCKET) {
            s = _Connect();
            if (s == NOSOCKET) {
                LOG("Adaptor : cannot connect to %s:%s",host,port);
                ADPSleep(2000);continue;
            }
            LOG("Adaptor : connected to %s:%s",host,port);
        }
        bool busy = false;
        int n = 0,b;
        while (n < (int)sizeof(buffer) && (b = HCCAAdaptorRead()) >= 0) buffer[n++] = b;
        if (n > 0) {                                                                // NABU to adaptor
            busy = true;
            if (send(s,(const char *)buffer,n,0) != n) { CLOSESOCKET(s);s = NOSOCKET;continue; }
        }
        if (pending >= 0 && HCCAAdaptorWrite(pending)) pending = -1;
        if (pending < 0) {                                                          // Adaptor to NABU
            int got = recv(s,(char *)buffer,1,0);
            if (got == 1) { busy = true;if (!HCCAAdaptorWrite(buffer[0])) pending = buffer[0]; }
            else if (got == 0) { LOG("Adaptor : %s:%s closed",host,port);CLOSESOCKET(s);s = NOSOCKET;continue; }
        }
        if (!busy) ADPSleep(1);
    }
}

#else

bool ADPSetExternal(const char *hostPort) { return false; }
bool ADPIsExternal(void) { return false; }
void ADPExternalTask(void) {}

#endif
