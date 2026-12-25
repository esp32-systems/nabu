// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_tcp.c
//      Purpose :   RetroNET's TCP client (D0h-D4h), and its server (D5h-D8h, not done)
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Sockets are BSD sockets : the PC's, or lwIP's on the board. Each connection keeps
//      what has arrived in a buffer, so D2h (bytes available) can say how many there are.
//      A connection that has closed still gives what is in its buffer ; then -1.
//
//      The adaptor's own server (D5h-D8h, set up in the real adaptor's settings) is not
//      done : it has no clients and nothing to read, and what is written to it is dropped.
//

#include "adaptor_local.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET SOCKETHANDLE;
#define NOSOCKET INVALID_SOCKET
#define CLOSESOCKET closesocket
#define WOULDBLOCK (WSAGetLastError() == WSAEWOULDBLOCK)
#else
#ifdef RUNTIME
#include <sys/socket.h>
#include <sys/select.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#else
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#endif
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
typedef int SOCKETHANDLE;
#define NOSOCKET (-1)
#define CLOSESOCKET close
#define WOULDBLOCK (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS)
#endif

#define CONNECTIONS     (8)                                                         // Open at once.
#define BUFFER_SIZE     (16384)
#define CONNECT_SECONDS (10)

typedef struct _connection {
    bool open;
    SOCKETHANDLE socket;
    bool closed;                                                                    // The other end has closed.
    uint8_t *buffer;
    int count;                                                                      // Bytes in the buffer.
} CONNECTION;

static CONNECTION connection[CONNECTIONS];

static void _NonBlocking(SOCKETHANDLE s) {
    #ifdef _WIN32
    u_long nb = 1;ioctlsocket(s,FIONBIO,&nb);
    #else
    fcntl(s,F_SETFL,fcntl(s,F_GETFL,0) | O_NONBLOCK);
    #endif
}

/**
 * @brief      Connect, waiting at most CONNECT_SECONDS.
 */
static SOCKETHANDLE _Connect(const char *host,uint16_t port) {
    struct addrinfo hints,*result;
    char service[8];
    snprintf(service,sizeof(service),"%u",port);
    memset(&hints,0,sizeof(hints));
    hints.ai_family = AF_UNSPEC;hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host,service,&hints,&result) != 0) return NOSOCKET;
    SOCKETHANDLE s = NOSOCKET;
    for (struct addrinfo *a = result;a != NULL && s == NOSOCKET;a = a->ai_next) {
        s = socket(a->ai_family,a->ai_socktype,a->ai_protocol);
        if (s == NOSOCKET) continue;
        _NonBlocking(s);
        bool ok = connect(s,a->ai_addr,(int)a->ai_addrlen) == 0;
        if (!ok && WOULDBLOCK) {                                                    // Wait for it.
            fd_set w;
            struct timeval tv = { CONNECT_SECONDS,0 };
            FD_ZERO(&w);FD_SET(s,&w);
            if (select(s + 1,NULL,&w,NULL,&tv) == 1) {
                int error = 0;
                socklen_t size = sizeof(error);
                getsockopt(s,SOL_SOCKET,SO_ERROR,(char *)&error,&size);
                ok = (error == 0);
            }
        }
        if (!ok) { CLOSESOCKET(s);s = NOSOCKET; }
    }
    freeaddrinfo(result);
    if (s != NOSOCKET) {
        int one = 1;
        setsockopt(s,IPPROTO_TCP,TCP_NODELAY,(const char *)&one,sizeof(one));
    }
    return s;
}

/**
 * @brief      Take in what has arrived.
 */
static void _Receive(CONNECTION *c) {
    while (!c->closed && c->count < BUFFER_SIZE) {
        int got = recv(c->socket,(char *)c->buffer + c->count,BUFFER_SIZE - c->count,0);
        if (got > 0) c->count += got;
        else {
            if (got == 0 || !WOULDBLOCK) c->closed = true;
            break;
        }
    }
}

static void _Close(int n) {
    CONNECTION *c = &connection[n];
    if (!c->open) return;
    CLOSESOCKET(c->socket);
    free(c->buffer);
    c->open = false;
}

static CONNECTION *_Handle(void) {                                                  // Reads the handle byte.
    uint8_t n = ADPGet();
    return (n < CONNECTIONS && connection[n].open) ? &connection[n] : NULL;
}

/**
 * @brief      D0h : connect.
 */
static void _Open(void) {
    char host[128];
    ADPGetString(host,sizeof(host));
    uint16_t port = ADPGet16();
    uint8_t wanted = ADPGet();
    int n = (wanted < CONNECTIONS && !connection[wanted].open) ? wanted : -1;
    for (int i = 0;i < CONNECTIONS && n < 0;i++) if (!connection[i].open) n = i;
    if (n < 0 || !ADPNetworkIsUp()) { ADPSend(0xFF);return; }
    uint32_t start = COMClock();
    SOCKETHANDLE s = _Connect(host,port);
    if (s == NOSOCKET) {
        LOG("Adaptor : cannot connect to %s:%u",host,port);
        ADPSend(0xFF);return;
    }
    CONNECTION *c = &connection[n];
    c->buffer = malloc(BUFFER_SIZE);
    if (c->buffer == NULL) { CLOSESOCKET(s);ADPSend(0xFF);return; }
    c->socket = s;c->open = true;c->closed = false;c->count = 0;
    LOG("Adaptor : connected to %s:%u in %ums",host,port,(unsigned)(COMClock() - start));
    ADPSend(n);
}

/**
 * @brief      A TCP command.
 *
 * @return     false if it is not one.
 */
bool ADPTCPCommand(uint8_t command) {
    CONNECTION *c;
    uint16_t length;
    switch (command) {
        case 0xD0:                                                                  // Connect
            _Open();break;

        case 0xD1:                                                                  // Close
            c = _Handle();
            if (c != NULL) _Close(c - connection);
            break;

        case 0xD2:                                                                  // Bytes to read
            c = _Handle();
            if (c != NULL) _Receive(c);
            ADPSend32(c == NULL || (c->closed && c->count == 0) ? (uint32_t)-1 : (uint32_t)c->count);
            break;

        case 0xD3:                                                                  // Read
            c = _Handle();length = ADPGet16();
            if (c != NULL) _Receive(c);
            if (c == NULL || (c->closed && c->count == 0)) { ADPSend32((uint32_t)-1);break; }
            if (length > c->count) length = c->count;
            ADPSend32(length);
            ADPSendBlock(c->buffer,length);
            memmove(c->buffer,c->buffer + length,c->count - length);
            c->count -= length;
            break;

        case 0xD4: {                                                                // Write
            c = _Handle();length = ADPGet16();
            uint8_t *data = ADPScratch();
            for (int i = 0;i < length;i++) data[i] = ADPGet();
            if (c == NULL || c->closed) { ADPSend32((uint32_t)-1);break; }
            int sent = 0;
            uint32_t start = COMClock();
            while (sent < length && COMClock() - start < 5000) {
                int n = send(c->socket,(const char *)data + sent,length - sent,0);
                if (n > 0) sent += n;
                else if (n < 0 && WOULDBLOCK) ADPSleep(1);
                else { c->closed = true;break; }
            }
            ADPSend32(c->closed ? (uint32_t)-1 : (uint32_t)sent);
            break;
        }

        case 0xD5:                                                                  // The server : no clients
        case 0xD6:                                                                  // nothing to read
            ADPSend(0);break;
        case 0xD7:
            ADPGet();ADPSend(0);break;
        case 0xD8:                                                                  // and writes are dropped.
            length = ADPGet();
            while (length-- > 0) ADPGet();
            break;

        default:
            return false;
    }
    return true;
}

/**
 * @brief      The NABU has been reset : close every connection.
 */
void ADPTCPReset(void) {
    for (int i = 0;i < CONNECTIONS;i++) _Close(i);
}
