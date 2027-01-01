// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_segment.c
//      Purpose :   Segments : their packets, from the storage, and the time segment
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As MAME's nabupc network adaptor (src/devices/bus/nabu/adapter.cpp). A packet is a 16
//      byte header, up to 991 bytes of data and a CRC-16 :
//
//          0-2     segment number, high byte first        11      type : 20h, + 81h the first
//          3       packet number                                  packet, + 10h the last
//          4       owner (01h)                            12-13   packet number, low byte first
//          5-8     tier (7Fh FFh FFh FFh)                 14-15   offset of the data in the
//          9-10    7Fh 80h                                        segment, high byte first
//
//      The CRC is CRC-16 CCITT (polynomial 1021h) from FFFFh over the header and data,
//      inverted, high byte first.
//
//      Segments are files in ADP_SEGMENT_DIRECTORY, named by their number in hex :
//
//          XXXXXX.pak      already in packets, each with a 2 byte length (low byte first)
//                          in front (as cloud.nabu.ca's "cycle N raw" files). The CRC is
//                          worked out again, as MAME does.
//          XXXXXX.nabu     the program itself, put into packets here, 991 bytes a packet.
//
//      A file on the storage comes first, so a segment can be replaced or added there : in
//      ADP_SEGMENT_DIRECTORY/<channel> (e.g. "software/nabu/segments/cycle 2 raw/000001.pak"), or, if
//      the channel is none, ADP_SEGMENT_DIRECTORY itself. Each request opens it and reads
//      just the packet asked for.
//
//      Otherwise it comes from cloud.nabu.ca over HTTPS : the chosen cycle's
//      "cycle N raw/XXXXXX.pak", or, if a program is the channel, that program as 000001
//      (when a program is the channel, a 000001 file on the storage is not used). The whole segment is downloaded, once, and kept in a cache in memory
//      (PSRAM on the board), the oldest dropped when the cache is full. Segments the cloud
//      does not have are remembered too, so they are not asked for again. (The NABU waits
//      for the answer to its request while a segment downloads : the adaptor has its own
//      task, so the emulation does not.)
//
//      Segment 7FFFFFh is the time : 02h 02h, the day of the week (1-7, Sunday 1), 54h (the
//      year, 1984 : the NABU's software knows no other), month, day, hour, minute, second.
//

#include "storage_module.h"
#include "adaptor_local.h"
#include <time.h>

/**
 * @brief      CRC-16 CCITT, from FFFFh, inverted at the end.
 */
uint16_t ADPCRC(const uint8_t *data,int size) {
    uint16_t crc = 0xFFFF;
    while (size-- > 0) {
        crc ^= (uint16_t)(*data++) << 8;
        for (int i = 0;i < 8;i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
    }
    return crc ^ 0xFFFF;
}

// *******************************************************************************************
//
//                  Where a segment's bytes are : a file, or memory (the cloud)
//
// *******************************************************************************************

static char channel[128] = ADP_DEFAULT_CHANNEL;
static uint32_t channelHash = 0;                                                    // (0 : the default, until set)
static bool channelIsCycle = true;

typedef struct _source {
    int32_t handle;                                                                 // A file, or < 0
    const uint8_t *data;                                                            // or memory,
    uint32_t size;                                                                  // this long.
    bool isPak;
} SOURCE;

static int32_t _Read(SOURCE *src,uint32_t offset,uint8_t *buffer,int32_t count) {
    if (src->handle >= 0) {
        if (FSSeek(src->handle,offset) < 0) return -1;
        return FSRead(src->handle,buffer,count);
    }
    if (offset >= src->size) return 0;
    if (offset + count > src->size) count = src->size - offset;
    memcpy(buffer,src->data + offset,count);
    return count;
}

// *******************************************************************************************
//
//                                  Files on the storage
//
// *******************************************************************************************

static int32_t _Open(uint32_t segment,bool *isPak) {
    static const char *forms[4] = { "%s%s/%06X.pak","%s%s/%06x.pak","%s%s/%06X.nabu","%s%s/%06x.nabu" };
    char name[200],channelPart[140];
    snprintf(channelPart,sizeof(channelPart),"%s%s",channel[0] == '\0' ? "" : "/",channel);
    for (int i = 0;i < 4;i++) {
        snprintf(name,sizeof(name),forms[i],ADP_SEGMENT_DIRECTORY,channelPart,(unsigned)segment);
        int32_t h = FSOpen(name);
        if (h >= 0) { *isPak = (i < 2);return h; }
    }
    return -1;
}

// *******************************************************************************************
//
//                                  The cloud, and its cache
//
// *******************************************************************************************

#define DOWNLOAD_TRIES  (3)
#define CACHE_ENTRIES   (128)
#define CACHE_BYTES     (8 * 1024 * 1024)                                           // At most, in all.

typedef struct _cached {
    uint32_t segment;
    uint32_t channel;                                                               // Which channel (its hash)
    uint8_t *data;                                                                  // NULL : the cloud has none.
    uint32_t size;
    bool isPak;
    uint32_t used;                                                                  // When last used (to drop the oldest)
} CACHED;

static CACHED cache[CACHE_ENTRIES];
static int cacheCount = 0;
static uint32_t cacheBytes = 0,useClock = 0;

// *******************************************************************************************
//
//      The channel : the catalogue's "Filename" (documents/adaptor.md). "cycle N raw" (or any
//      name ending " raw") is a directory of a cycle's segments ; anything else is a program,
//      HomeBrew/titles/<name>, which is segment 000001 (and there are no others). "" : none.
//
// *******************************************************************************************


void ADPSetChannel(const char *name) {
    snprintf(channel,sizeof(channel),"%s",name);
    int n = strlen(channel);
    channelIsCycle = (n >= 4 && strcmp(channel + n - 4," raw") == 0);
    channelHash = 2166136261u;                                                      // FNV-1a
    for (int i = 0;i < n;i++) channelHash = (channelHash ^ (uint8_t)channel[i]) * 16777619u;
}

const char *ADPGetChannel(void) {
    return channel;
}

void ADPSetCycle(int c) {
    char name[32];
    if (c <= 0) name[0] = '\0';
    else snprintf(name,sizeof(name),"cycle %d raw",c);
    ADPSetChannel(name);
}

static bool _IsProgram(void) {                                                      // A program, not a cycle.
    return channel[0] != '\0' && !channelIsCycle;
}

/**
 * @brief      Add a name to a URL, %-escaping what must be.
 */
static void _Escape(char *url,int size,const char *name) {
    int n = strlen(url);
    for (;*name != '\0' && n < size - 4;name++) {
        unsigned char c = *name;
        if (isalnum(c) || strchr("-_.~/",c) != NULL) url[n++] = c;
        else n += sprintf(url + n,"%%%02X",c);
    }
    url[n] = '\0';
}

static void _Drop(int n) {
    cacheBytes -= cache[n].size;
    free(cache[n].data);
    cache[n] = cache[--cacheCount];
}

static bool _HasLetters(uint32_t segment) {                                         // A-F in its hex name ?
    for (int i = 0;i < 6;i++) if (((segment >> (i * 4)) & 15) > 9) return true;
    return false;
}

/**
 * @brief      Find a segment in the cache, downloading it if it is not there.
 *
 * @return     Its entry (data NULL if the cloud has none), or NULL if the cloud could not be
 *             asked (no network) : then it is asked again next time.
 */
static CACHED *_Cloud(uint32_t segment) {
    if (channel[0] == '\0') return NULL;
    if (_IsProgram() && segment != 1) return NULL;                                  // A program is only 000001.
    for (int i = 0;i < cacheCount;i++) {
        if (cache[i].segment == segment && cache[i].channel == channelHash) {
            cache[i].used = ++useClock;
            return &cache[i];
        }
    }
    if (!ADPNetworkIsUp()) return NULL;
    uint8_t *data = NULL;
    uint32_t size = 0;
    char url[256];
    for (int form = 0;form < 2 && data == NULL;form++) {                            // Upper case hex, then lower.
        if (form == 1 && (_IsProgram() || !_HasLetters(segment))) break;           // (The same name again.)
        strcpy(url,_IsProgram() ? "https://cloud.nabu.ca/HomeBrew/titles/" : "https://cloud.nabu.ca/");
        _Escape(url,sizeof(url),channel);
        if (!_IsProgram()) snprintf(url + strlen(url),sizeof(url) - strlen(url),form == 0 ? "/%06X.pak" : "/%06x.pak",(unsigned)segment);
        uint32_t start = COMClock();
        int tries = 1;
        while (!ADPHttpAsk(url,&data,&size)) {                                      // It failed, so try again : the NABU
            if (tries++ == DOWNLOAD_TRIES || !ADPNetworkIsUp()) return NULL;        // would be told that there isn't one.
            ADPSleep(500);
        }
        if (size < (_IsProgram() ? 1 : 18)) {
            free(data);data = NULL;
        } else {
            LOG("Adaptor : %06X from \"%s\", %u bytes in %ums",(unsigned)segment,channel,(unsigned)size,
                                                                    (unsigned)(COMClock() - start));
        }
    }
    if (data == NULL) LOG("Adaptor : \"%s\" has no %06X",channel,(unsigned)segment);
    while (cacheCount > 0 && (cacheCount == CACHE_ENTRIES || cacheBytes + size > CACHE_BYTES)) {
        int oldest = 0;
        for (int i = 1;i < cacheCount;i++) if (cache[i].used < cache[oldest].used) oldest = i;
        _Drop(oldest);
    }
    CACHED *c = &cache[cacheCount++];
    c->segment = segment;c->channel = channelHash;c->data = data;c->size = (data == NULL) ? 0 : size;
    c->isPak = !_IsProgram();
    c->used = ++useClock;
    cacheBytes += c->size;
    return c;
}

// *******************************************************************************************
//
//                                      Segments
//
// *******************************************************************************************

/**
 * @brief      Find a segment : a file, or the cloud.
 *
 * @return     false if there is none.
 */
static bool _Find(uint32_t segment,SOURCE *src) {
    src->handle = (_IsProgram() && segment == 1) ? -1 : _Open(segment,&src->isPak);  // (A program is the 000001.)
    if (src->handle >= 0) return true;
    CACHED *c = _Cloud(segment);
    if (c == NULL || c->data == NULL) return false;
    src->data = c->data;src->size = c->size;src->isPak = c->isPak;
    return true;
}

static void _Close(SOURCE *src) {
    if (src->handle >= 0) FSClose(src->handle);
}

bool ADPSegmentExists(uint32_t segment) {
    SOURCE src;
    if (segment == ADP_TIME_SEGMENT) return true;
    if (!_Find(segment,&src)) return false;
    _Close(&src);
    return true;
}

/**
 * @brief      Make a packet from part of a program (.nabu, or the time).
 */
static void _MakePacket(uint32_t segment,int packet,const uint8_t *data,int size,bool last,ADPPACKET *p) {
    uint8_t *h = p->data;
    uint32_t offset = (uint32_t)packet * 991;
    h[0] = (segment >> 16) & 0xFF;h[1] = (segment >> 8) & 0xFF;h[2] = segment & 0xFF;
    h[3] = packet;h[4] = 0x01;
    h[5] = 0x7F;h[6] = h[7] = h[8] = 0xFF;
    h[9] = 0x7F;h[10] = 0x80;
    h[11] = 0x20 | (packet == 0 ? 0x81 : 0) | (last ? 0x10 : 0);
    h[12] = packet;h[13] = 0;
    h[14] = (offset >> 8) & 0xFF;h[15] = offset & 0xFF;
    memcpy(h + 16,data,size);
    uint16_t crc = ADPCRC(h,16 + size);
    h[16 + size] = crc >> 8;h[17 + size] = crc & 0xFF;
    p->size = 18 + size;
}

static void _TimePacket(ADPPACKET *p) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    uint8_t d[9] = { 0x02,0x02,t->tm_wday + 1,0x54,t->tm_mon + 1,t->tm_mday,t->tm_hour,t->tm_min,t->tm_sec };
    _MakePacket(ADP_TIME_SEGMENT,0,d,9,true,p);
}

/**
 * @brief      Get a packet of a segment.
 *
 * @param[in]  segment  The segment number
 * @param[in]  packet   The packet number (0 first)
 * @param[out] p        The packet
 *
 * @return     false if there is no such packet.
 */
bool ADPGetPacket(uint32_t segment,int packet,ADPPACKET *p) {
    STGLoading();
    if (segment == ADP_TIME_SEGMENT) {
        if (packet != 0) return false;
        _TimePacket(p);return true;
    }
    SOURCE src;
    bool ok = false;
    if (!_Find(segment,&src)) return false;
    if (src.isPak) {                                                                // Walk the length words to it.
        uint32_t position = 0;
        for (int n = 0;n <= packet;n++) {
            uint8_t length[2];
            if (_Read(&src,position,length,2) != 2) break;
            int size = length[0] | (length[1] << 8);
            if (size < 18 || size > ADP_PACKET_MAX) break;
            if (n == packet) {
                if (_Read(&src,position + 2,p->data,size) == size) {
                    uint16_t crc = ADPCRC(p->data,size - 2);
                    p->data[size - 2] = crc >> 8;p->data[size - 1] = crc & 0xFF;
                    p->size = size;ok = true;
                }
                break;
            }
            position += 2 + size;
        }
    } else {                                                                        // .nabu : 991 bytes a packet.
        uint8_t data[991 + 1];
        int32_t got = _Read(&src,(uint32_t)packet * 991,data,992);                  // (One more : is there more ?)
        if (got > 0) {
            int size = got > 991 ? 991 : got;
            _MakePacket(segment,packet,data,size,got <= 991,p);
            ok = true;
        }
    }
    _Close(&src);
    return ok;
}
