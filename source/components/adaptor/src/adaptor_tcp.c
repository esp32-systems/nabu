// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_tcp.c
//      Purpose :   RetroNET's TCP client (D0h-D4h), its server (D5h-D8h), and names (EDh)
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
//      The adaptor has a server of its own (D5h-D8h), for others to connect to the NABU. Its port
//      is set in the menu, and it is off until it is. What its clients send goes into one buffer,
//      and what the NABU writes goes to all of them.
//
//      EDh has a ping, looking up a name, and the space on the disk. A ping needs a kind of socket
//      that programs aren't usually allowed, so it is always answered "no reply". EEh, a shell on
//      the computer that the adaptor is on, is always refused.
//

#include "adaptor_local.h"
#include "storage_module.h"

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
#include <arpa/inet.h>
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

// *******************************************************************************************
//
//                                        The server
//
// *******************************************************************************************

#define CLIENTS         (4)                                                         // At once

static volatile int serverPort = 0;                                                 // What it should be. 0 is off
static int listeningPort = 0;                                                       // What it is
static SOCKETHANDLE listening = NOSOCKET;
static SOCKETHANDLE client[CLIENTS];
static int clients = 0;
static uint8_t incoming[1024];                                                      // What they have sent
static int incomingCount = 0;

void ADPSetServerPort(int port) { serverPort = port; }
int ADPGetServerPort(void) { return serverPort; }

static void _DropClient(int n) {
    CLOSESOCKET(client[n]);
    client[n] = client[--clients];
}

static void _StopServer(void) {
    while (clients > 0) _DropClient(0);
    if (listening != NOSOCKET) CLOSESOCKET(listening);
    listening = NOSOCKET;listeningPort = 0;incomingCount = 0;
}

static void _StartServer(int port) {
    struct sockaddr_in a;
    int one = 1;
    listeningPort = port;                                                           // (So that it is only tried once.)
    listening = socket(AF_INET,SOCK_STREAM,0);
    if (listening == NOSOCKET) return;
    #ifndef _WIN32                                                                  // (On Windows it would share the port.)
    setsockopt(listening,SOL_SOCKET,SO_REUSEADDR,(const char *)&one,sizeof(one));
    #else
    setsockopt(listening,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char *)&one,sizeof(one));
    #endif
    memset(&a,0,sizeof(a));
    a.sin_family = AF_INET;a.sin_port = htons(port);a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(listening,(struct sockaddr *)&a,sizeof(a)) != 0 || listen(listening,CLIENTS) != 0) {
        LOG("Adaptor : can't have a server on port %d",port);
        CLOSESOCKET(listening);listening = NOSOCKET;
        return;
    }
    _NonBlocking(listening);
    LOG("Adaptor : its server is on port %d",port);
}

/**
 * @brief      Let clients in, and take what they have sent.
 */
static void _Server(void) {
    static bool wasUp = false;
    const bool up = ADPNetworkIsUp();
    if (listeningPort != 0 && (listeningPort != serverPort || !up)) _StopServer();
    if (up && !wasUp) listeningPort = 0;
    wasUp = up;
    if (!up || serverPort == 0) return;
    if (listeningPort == 0) _StartServer(serverPort);
    if (listening == NOSOCKET) return;
    SOCKETHANDLE s = accept(listening,NULL,NULL);
    if (s != NOSOCKET) {
        if (clients == CLIENTS) CLOSESOCKET(s);
        else { _NonBlocking(s);client[clients++] = s;LOG("Adaptor : its server has %d clients",clients); }
    }
    for (int i = clients - 1;i >= 0;i--) {
        const int room = sizeof(incoming) - incomingCount;
        if (room == 0) break;
        const int got = recv(client[i],(char *)incoming + incomingCount,room,0);
        if (got > 0) incomingCount += got;
        else if (got == 0 || !WOULDBLOCK) _DropClient(i);
    }
}

static void _ServerWrite(void) {                                                    // To all of them
    uint8_t text[256];
    const int length = ADPGet();
    for (int i = 0;i < length;i++) text[i] = ADPGet();
    _Server();
    for (int i = clients - 1;i >= 0;i--) {
        int sent = 0;
        const uint32_t start = COMClock();
        while (sent < length) {
            const int n = send(client[i],(const char *)text + sent,length - sent,0);
            if (n > 0) { sent += n;continue; }
            if (n == 0 || !WOULDBLOCK || COMClock() - start > 1000) { _DropClient(i);break; }
            ADPSleep(1);
        }
    }
}

/**
 * @brief      The NABU isn't asking for anything.
 */
void ADPTCPIdle(void) {
    static uint32_t last = 0;
    if (COMClock() - last < 50) return;
    last = COMClock();
    _Server();
}

// *******************************************************************************************
//
//                                      Names, and the disk
//
// *******************************************************************************************

/**
 * @brief      Find a name's address, as text.
 *
 * @return     0, or -1 if it isn't known.
 */
int ADPFindAddress(const char *host,char *address,int size) {
    struct addrinfo hints,*result = NULL;
    memset(&hints,0,sizeof(hints));
    hints.ai_family = AF_INET;hints.ai_socktype = SOCK_STREAM;
    if (host[0] == '\0' || getaddrinfo(host,NULL,&hints,&result) != 0 || result == NULL) return -1;
    const uint32_t a = ntohl(((struct sockaddr_in *)result->ai_addr)->sin_addr.s_addr);
    snprintf(address,size,"%u.%u.%u.%u",(unsigned)(a >> 24),(unsigned)(a >> 16) & 255,(unsigned)(a >> 8) & 255,(unsigned)a & 255);
    freeaddrinfo(result);
    return 0;
}

static void _Tools(void) {
    char host[256],address[32];
    switch (ADPGet()) {
        case 0x00:                                                                  // Ping
            ADPGetString(host,sizeof(host));
            ADPSend32((uint32_t)(!ADPNetworkIsUp() ? -8 : ADPFindAddress(host,address,sizeof(address)) < 0 ? -3 : -7));
            break;
        case 0x01:                                                                  // A name's address
            ADPGetString(host,sizeof(host));
            if (!ADPNetworkIsUp()) ADPSendString("There is no network",255);
            else ADPSendString(ADPFindAddress(host,address,sizeof(address)) < 0 ? "The name isn't known" : address,255);
            break;
        case 0x02: {                                                                // Room on the disk, in bytes
            const uint64_t room = (uint64_t)FSFreeSpace() * 1024;
            ADPSend32((uint32_t)room);ADPSend32((uint32_t)(room >> 32));
            break;
        }
        case 0x03:                                                                  // What the CP/M drives use
            ADPSend32(0);ADPSend32(0);break;
    }
}

static void _Shell(void) {
    switch (ADPGet()) {
        case 0x01:ADPSend(0xFF);break;                                              // Start one : no
        case 0x02:ADPGet();break;
        case 0x03:ADPGet();ADPSend32((uint32_t)-1);break;
        case 0x04:ADPGet();ADPGet16();ADPSend32((uint32_t)-1);break;
        case 0x05: {
            ADPGet();
            uint16_t length = ADPGet16();
            while (length-- > 0) ADPGet();
            ADPSend32((uint32_t)-1);
            break;
        }
    }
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

        case 0xD5:                                                                  // The server : how many clients
            _Server();ADPSend(clients);break;
        case 0xD6:                                                                  // How much they have sent
            _Server();ADPSend(incomingCount > 255 ? 255 : incomingCount);break;
        case 0xD7:                                                                  // Read it
            length = ADPGet();_Server();
            if (length > incomingCount) length = incomingCount;
            ADPSend(length);ADPSendBlock(incoming,length);
            incomingCount -= length;
            memmove(incoming,incoming + length,incomingCount);
            break;
        case 0xD8:                                                                  // Write to them all
            _ServerWrite();break;

        case 0xED:_Tools();break;
        case 0xEE:_Shell();break;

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
    _StopServer();
}
