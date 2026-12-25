// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_http.c
//      Purpose :   The built-in network adaptor : getting web pages and files.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The network's own task does the work, and the adaptor's waits for it here, so the NABU keeps
//      running.
//

#include "adaptor_local.h"

#define PIECE       (16384)                                                         // Read at once
#define LONGEST     (16 * 1024 * 1024)                                              // No more than this is taken

bool ADPNetworkIsUp(void) { return NETGetState() == NET_READY; }

/**
 * @brief      Ask the network for something, and wait until it is done.
 *
 * @param      into  Where what is read goes, or NULL
 *
 * @return     Its result, or an error
 */
static int _Ask(NETACTION action,int connection,const void *data,int size,uint8_t *into) {
    NETREQUEST *r = NETAsk(action,connection,data,size);
    if (r == NULL) return NETERR_OTHER;
    NETWait(r);
    int result = r->result;
    if (into != NULL && result > 0) memcpy(into,r->data,result);
    NETForget(r);
    return result;
}

/**
 * @brief      Get a web page or file, whole.
 *
 * @param[in]  url   Its address
 * @param      data  Its bytes (to free), or NULL if the server says that there isn't one
 * @param      size  Its size
 *
 * @return     false if it couldn't be asked for, or didn't all come.
 */
bool ADPHttpAsk(const char *url,uint8_t **data,uint32_t *size) {
    uint32_t room = 0,used = 0;
    uint8_t *body = NULL;
    int count = 0;
    *data = NULL;*size = 0;
    int connection = _Ask(NET_OPEN,0,url,strlen(url) + 1,NULL);
    if (connection == NETERR_NOTFOUND) return true;
    if (connection < 0) { LOG("Adaptor : could not get %s (%d)",url,connection);return false; }
    do {
        if (used + PIECE > room) {
            room = room * 2 + PIECE;
            uint8_t *bigger = realloc(body,room);
            if (bigger == NULL) { count = NETERR_OTHER;break; }
            body = bigger;
        }
        count = _Ask(NET_READ,connection,NULL,PIECE,body + used);
        if (count > 0) used += count;
    } while (count > 0 && used < LONGEST);
    _Ask(NET_CLOSE,connection,NULL,0,NULL);
    if (count != 0) { LOG("Adaptor : %s didn't all come (%d)",url,count);free(body);return false; }
    *data = body;*size = used;
    return true;
}

/**
 * @brief      The same, when there should be one.
 *
 * @return     true if it was got.
 */
bool ADPHttpGet(const char *url,uint8_t **data,uint32_t *size) {
    *data = NULL;*size = 0;
    if (!ADPNetworkIsUp()) { LOG("Adaptor : no network for %s",url);return false; }
    if (!ADPHttpAsk(url,data,size)) return false;
    if (*data == NULL) LOG("Adaptor : there is no %s",url);
    return *data != NULL;
}
