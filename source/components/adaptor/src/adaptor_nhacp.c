// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_nhacp.c
//      Purpose :   NHACP, the other protocol that NABU programs use for files (8Fh)
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from its specification, version 0.1 (github.com/NHACP-IF/NHACP-specification).
//
//      A request is 8Fh, the session, a length word, then that many bytes : the first is what is
//      wanted. The reply is a length word, then as many bytes, the first saying what they are. If the
//      session was started with a CRC, both have one more byte at the end, counted in the length ;
//      the request's CRC has its header in it, and one that is 0 isn't checked.
//
//      Session 0 is the system's : starting it ends all the others. Programs have 1 to SESSIONS - 1.
//      Each has its own files, 0 to FILES - 1.
//
//      Files are in the same place as RetroNET's (adaptor_files.c), and a name means the same there.
//      They stay on the storage, not in memory, as they are often CP/M's disks. One that starts
//      http:// or https:// is downloaded, and can't be written to.
//
//      The first version's 0AFh, which turns the whole link over to it, isn't here : RetroNET uses
//      that for something else.
//

#include "adaptor_local.h"
#include "storage_module.h"
#include <time.h>

#define SESSIONS        (6)
#define FILES           (8)                                                         // Open in each
#define MOST_DATA       (8192)                                                      // In a read or a write
#define MOST_REQUEST    (8256)
#define MOST_LISTED     (512)
#define NAME_SIZE       (192)

enum { ENONE = 0,ENOTSUPPORTED = 1,ENOTPERMITTED,ENOFILE,EINOUT,EBADFILE,ENOMEMORY,EACCESS,EBUSYFILE,EEXISTS,
       EISDIRECTORY,EINVALID,ETOOMANY,ETOOBIG,ENOSPACE,ENOSEEK,ENOTDIRECTORY,ENOTEMPTYDIR,ENOSESSION,
       ETOOMANYSESSIONS,ETRYAGAIN,EPROTECTED };

static const char *errorText[] = {
    "Something went wrong","Not supported","Not permitted","No such file","Can't read or write it","Not an open file",
    "Out of memory","Access denied","That one is in use","It is there already","It is a directory","Not a valid request",
    "Too many open files","Too big","Out of space","Can't seek in it","Not a directory","The directory isn't empty",
    "No such session","Too many sessions","Try again later","It is write protected"
};
#define ERRORS          ((int)(sizeof(errorText) / sizeof(errorText[0])))

typedef struct {
    bool open,isDirectory,isRemote;
    bool canWrite;
    bool isProtected;                                                               // Writing gives EPROTECTED, not EBADFILE
    int32_t handle;                                                                 // On the storage,
    uint8_t *data;                                                                  // or what was downloaded
    uint32_t size,position;
    char path[NAME_SIZE];
    FSOBJECTINFO *list;                                                             // What was in it
    int listCount,listNext;
} NFILE;

static struct {
    bool active,crc;
    NFILE file[FILES];
} session[SESSIONS];

static uint8_t *request,*reply;                                                     // Both in the scratch area
static int requestSize,replySize,at;                                                // at : the next argument

// *******************************************************************************************
//
//                                  Requests and replies
//
// *******************************************************************************************

/**
 * @brief      The CRC : 8 bits, polynomial 9Bh, from FFh.
 */
static uint8_t _CRC(uint8_t crc,const uint8_t *data,int size) {
    while (size-- > 0) {
        crc ^= *data++;
        for (int i = 0;i < 8;i++) crc = (crc & 0x80) ? (crc << 1) ^ 0x9B : crc << 1;
    }
    return crc;
}

static uint8_t _Get8(void) { return (at < requestSize) ? request[at++] : 0; }
static uint16_t _Get16(void) { uint16_t n = _Get8();return n | (_Get8() << 8); }
static uint32_t _Get32(void) { uint32_t n = _Get16();return n | ((uint32_t)_Get16() << 16); }

/**
 * @brief      A string : its length, then its characters, which a 0 can end sooner.
 */
static void _GetString(char *s,int size) {
    int length = _Get8(),n = 0;
    bool ended = false;
    while (length-- > 0) {
        char c = _Get8();
        if (c == '\0') ended = true;
        if (!ended && n < size - 1) s[n++] = c;
    }
    s[n] = '\0';
}

static void _Put8(uint8_t n) { reply[replySize++] = n; }
static void _Put16(uint16_t n) { _Put8(n & 0xFF);_Put8(n >> 8); }
static void _Put32(uint32_t n) { _Put16(n & 0xFFFF);_Put16(n >> 16); }

static void _PutString(const char *s,int most) {
    int n = strlen(s);
    if (n > most) n = most;
    _Put8(n);
    memcpy(reply + replySize,s,n);replySize += n;
}

static void _Error(int code) { replySize = 0;_Put8(0x82);_Put16(code);_Put8(0); }

/**
 * @brief      OK, or an error if there was one.
 */
static void _Done(int code) {
    if (code != ENONE) _Error(code); else _Put8(0x81);
}

static void _SendReply(bool crc) {
    if (replySize == 0) return;                                                     // (Some have none.)
    if (crc) { const uint8_t c = _CRC(0xFF,reply,replySize);_Put8(c); }
    ADPSend16(replySize);
    ADPSendBlock(reply,replySize);
}

// *******************************************************************************************
//
//                                          Files
//
// *******************************************************************************************

static int _FromStorage(int32_t e) {                                                // The storage's errors
    switch (e) {
        case FSERR_BADNAME:     return EINVALID;
        case FSERR_EXIST:       return ENOFILE;
        case FSERR_PROTECTED:   return EACCESS;
        default:                return EINOUT;
    }
}

static void _CloseFile(NFILE *f) {
    if (!f->open) return;
    if (f->handle >= 0) FSClose(f->handle);
    free(f->data);free(f->list);
    memset(f,0,sizeof(NFILE));
}

static void _EndSession(int n) {
    for (int i = 0;i < FILES;i++) _CloseFile(&session[n].file[i]);
    session[n].active = false;
}

static NFILE *_File(int s) {                                                        // Gets its number : NULL if it isn't open
    const uint8_t n = _Get8();
    return (n < FILES && session[s].file[n].open) ? &session[s].file[n] : NULL;
}

/**
 * @brief      Read from it. Past its end there is nothing.
 *
 * @return     How much there was, or less than 0.
 */
static int32_t _Read(NFILE *f,uint32_t offset,uint8_t *data,uint32_t count) {
    if (offset >= f->size) return 0;
    if (count > f->size - offset) count = f->size - offset;
    if (f->isRemote) { memcpy(data,f->data + offset,count);return count; }
    if (FSSeek(f->handle,offset) < 0) return -1;
    return FSRead(f->handle,data,count);
}

/**
 * @brief      Write to it. What is between its end and there is filled with 0s.
 *
 * @return     An error, or 0.
 */
static int _Write(NFILE *f,uint32_t offset,const uint8_t *data,uint32_t count) {
    static const uint8_t zeros[512];
    if (f->isProtected) return EPROTECTED;
    if (!f->canWrite) return EBADFILE;
    if (offset > f->size && FSSeek(f->handle,f->size) < 0) return EINOUT;
    while (offset > f->size) {
        const uint32_t n = (offset - f->size > sizeof(zeros)) ? sizeof(zeros) : offset - f->size;
        if (FSWrite(f->handle,(void *)zeros,n) != (int32_t)n) return ENOSPACE;
        f->size += n;
    }
    if (count == 0) return ENONE;
    if (FSSeek(f->handle,offset) < 0) return EINOUT;
    if (FSWrite(f->handle,(void *)data,count) != (int32_t)count) return ENOSPACE;
    if (offset + count > f->size) f->size = offset + count;
    FSSync(f->handle);
    return ENONE;
}

/**
 * @brief      Change its size. The storage can't make one shorter, so it is copied over itself.
 */
static int _SetSize(NFILE *f,uint32_t size) {
    if (f->isProtected) return EPROTECTED;
    if (!f->canWrite) return EBADFILE;
    if (size >= f->size) return _Write(f,size,NULL,0);
    uint8_t *kept = malloc(size + 1);
    if (kept == NULL) return ENOMEMORY;
    int error = (_Read(f,0,kept,size) == (int32_t)size) ? ENONE : EINOUT;
    if (error == ENONE) {
        FSClose(f->handle);
        f->handle = FSOpenMode(f->path,FSMODE_READ | FSMODE_WRITE | FSMODE_CREATE);
        f->size = 0;
        error = (f->handle < 0) ? EINOUT : _Write(f,0,kept,size);
    }
    free(kept);
    return error;
}

/**
 * @brief      What is there ?
 *
 * @return     false if nothing is. The store itself is a directory.
 */
static bool _Status(char *path,FSOBJECTINFO *info) {
    memset(info,0,sizeof(FSOBJECTINFO));
    if (strcmp(path,ADP_STORE_DIRECTORY) == 0) { info->isDirectory = true;return true; }
    return FSStatus(path,info) >= 0;
}

/**
 * @brief      01h : open a file, or a directory.
 *
 * @return     An error, or 0.
 */
static int _Open(int s) {
    char name[NAME_SIZE];
    const uint8_t wanted = _Get8();
    const uint16_t flags = _Get16();
    const int access = flags & 7;                                                   // 0 read, 1 write, 2 write if it can be
    int n = wanted;
    _GetString(name,sizeof(name));
    if (access > 2) return EINVALID;
    if (wanted == 0xFF) {
        for (n = 0;n < FILES && session[s].file[n].open;n++) {}
        if (n == FILES) return ETOOMANY;
    } else if (n >= FILES) return EBADFILE;
    else if (session[s].file[n].open) return EBUSYFILE;
    NFILE *f = &session[s].file[n];
    memset(f,0,sizeof(NFILE));
    f->handle = -1;
    if (ADPIsURL(name)) {
        if (flags & 8) return ENOTDIRECTORY;
        if (access == 1) return EACCESS;
        if (!ADPHttpGet(name,&f->data,&f->size)) return ENOFILE;
        f->isRemote = true;f->isProtected = (access == 2);
    } else {
        FSOBJECTINFO info;
        if (!ADPFilePath(name,f->path,sizeof(f->path))) return EACCESS;
        if (strcmp(f->path,ADP_STORE_DIRECTORY) == 0) ADPMakeDirectories(ADP_STORE_DIRECTORY "/");
        const bool isThere = _Status(f->path,&info);
        if (!isThere && (flags & 0x18) != 0x10) return ENOFILE;                     // (It can't make a directory.)
        if (isThere && (flags & 0x30) == 0x30) return EEXISTS;
        f->isDirectory = info.isDirectory;
        if (f->isDirectory && !(flags & 8)) return EISDIRECTORY;
        if (!f->isDirectory && (flags & 8)) return ENOTDIRECTORY;
        if (!f->isDirectory) {
            if (info.isProtected && access == 1) return EACCESS;
            f->isProtected = info.isProtected && access == 2;
            f->canWrite = access != 0 && !info.isProtected;
            int mode = f->canWrite ? FSMODE_READ | FSMODE_WRITE : FSMODE_READ;
            if (!isThere) {
                ADPMakeDirectories(f->path);
                const int32_t made = FSOpenMode(f->path,FSMODE_WRITE | FSMODE_CREATE);
                if (made < 0) return _FromStorage(made);
                FSClose(made);
            } else if ((flags & 0x40) && f->canWrite) mode |= FSMODE_CREATE;        // Empty it
            f->handle = FSOpenMode(f->path,mode);
            if (f->handle < 0) return _FromStorage(f->handle);
            f->size = FSSize(f->handle);
        }
    }
    f->open = true;
    _Put8(0x83);_Put8(n);_Put32(f->size);
    return ENONE;
}

/**
 * @brief      The date and time, as 14 digits.
 */
static void _PutTime(int year,int month,int day,int hour,int minute,int second) {
    char s[40];
    snprintf(s,sizeof(s),"%04d%02d%02d%02d%02d%02d",year % 10000,month % 100,day % 100,hour % 100,minute % 100,second % 100);
    memcpy(reply + replySize,s,14);replySize += 14;
}

static void _PutNow(void) {
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    _PutTime(t->tm_year + 1900,t->tm_mon + 1,t->tm_mday,t->tm_hour,t->tm_min,t->tm_sec);
}

static void _PutInformation(const FSOBJECTINFO *info,bool canWrite,uint32_t size,const char *name,int most) {
    _Put8(0x86);
    if (info->date == 0) _PutNow();                                                 // (It isn't known.)
    else _PutTime((info->date >> 9) + 1980,(info->date >> 5) & 15,info->date & 31,info->time >> 11,(info->time >> 5) & 63,(info->time & 31) * 2);
    _Put16(1 | (canWrite ? 2 : 0) | (info->isDirectory ? 4 : 0));
    _Put32(info->isDirectory ? 0 : size);
    _PutString(name,most);
}

/**
 * @brief      0Eh : make a list of what is in a directory.
 */
static int _List(NFILE *f) {
    char pattern[NAME_SIZE];
    FSOBJECTINFO info;
    _GetString(pattern,sizeof(pattern));
    if (f == NULL) return EBADFILE;
    if (!f->isDirectory) return ENOTDIRECTORY;
    free(f->list);
    f->listCount = f->listNext = 0;
    f->list = malloc(sizeof(FSOBJECTINFO) * MOST_LISTED);
    if (f->list == NULL) return ENOMEMORY;
    const int32_t d = FSOpenDirectory(f->path);
    if (d < 0) return _FromStorage(d);
    while (f->listCount < MOST_LISTED && FSReadDirectory(d,&info) >= 0) {
        if (info.name[0] == '.' || info.isHidden) continue;
        if (pattern[0] != '\0' && !ADPFileMatch(pattern,info.name)) continue;
        f->list[f->listCount++] = info;
    }
    FSCloseDirectory(d);
    FSOBJECTINFO *smaller = realloc(f->list,sizeof(FSOBJECTINFO) * (f->listCount + 1));
    if (smaller != NULL) f->list = smaller;
    return ENONE;
}

/**
 * @brief      Is a file open, in any session ?
 */
static bool _IsOpen(const char *path) {
    for (int s = 0;s < SESSIONS;s++) {
        for (int i = 0;i < FILES;i++) {
            if (session[s].file[i].open && !session[s].file[i].isRemote && strcmp(session[s].file[i].path,path) == 0) return true;
        }
    }
    return false;
}

static int _RemovePath(char *path,bool directory) {
    FSOBJECTINFO info;
    if (strcmp(path,ADP_STORE_DIRECTORY) == 0) return EACCESS;
    if (!_Status(path,&info)) return ENOFILE;
    if (info.isDirectory != directory) return directory ? ENOTDIRECTORY : EISDIRECTORY;
    if (_IsOpen(path)) return EBUSYFILE;
    if (directory) {
        const int32_t d = FSOpenDirectory(path);
        const bool isEmpty = d < 0 || FSReadDirectory(d,&info) < 0;
        if (d >= 0) FSCloseDirectory(d);
        if (!isEmpty) return ENOTEMPTYDIR;
    }
    const int32_t e = FSRemove(path);
    return (e < 0) ? _FromStorage(e) : ENONE;
}

static int _Remove(void) {
    char name[NAME_SIZE],path[NAME_SIZE];
    const uint16_t flags = _Get16();
    _GetString(name,sizeof(name));
    if (ADPIsURL(name)) return ENOTSUPPORTED;
    if (!ADPFilePath(name,path,sizeof(path))) return EACCESS;
    return _RemovePath(path,(flags & 1) != 0);
}

static int _Rename(void) {
    char name[NAME_SIZE],from[NAME_SIZE],to[NAME_SIZE];
    FSOBJECTINFO a,b;
    bool ok = true;
    _GetString(name,sizeof(name));ok = !ADPIsURL(name) && ADPFilePath(name,from,sizeof(from));
    _GetString(name,sizeof(name));ok = ok && !ADPIsURL(name) && ADPFilePath(name,to,sizeof(to));
    if (!ok || strcmp(from,ADP_STORE_DIRECTORY) == 0) return EACCESS;
    if (!_Status(from,&a)) return ENOFILE;
    if (strcmp(from,to) == 0) return ENONE;
    if (_IsOpen(from)) return EBUSYFILE;
    if (_Status(to,&b)) {
        if (a.isDirectory != b.isDirectory) return b.isDirectory ? EISDIRECTORY : ENOTDIRECTORY;
        const int e = _RemovePath(to,b.isDirectory);
        if (e != ENONE) return e;
    }
    const int32_t e = FSRename(from,to);
    return (e < 0) ? _FromStorage(e) : ENONE;
}

static int _MakeDirectory(void) {
    char name[NAME_SIZE],path[NAME_SIZE];
    FSOBJECTINFO info;
    _GetString(name,sizeof(name));
    if (ADPIsURL(name)) return ENOTSUPPORTED;
    if (!ADPFilePath(name,path,sizeof(path))) return EACCESS;
    if (_Status(path,&info)) return EEXISTS;
    ADPMakeDirectories(path);
    const int32_t e = FSCreateDirectory(path);
    return (e < 0) ? _FromStorage(e) : ENONE;
}

/**
 * @brief      Read, for the three requests that do.
 *
 * @param[in]  whole  A block : what isn't there is 0s
 */
static int _Get(NFILE *f,uint32_t offset,uint16_t length,bool whole,bool moves) {
    if (f == NULL) return EBADFILE;
    if (f->isDirectory) return EISDIRECTORY;
    if (length > MOST_DATA) return EINVALID;
    const int32_t got = _Read(f,offset,reply + 3,length);
    if (got < 0) return EINOUT;
    int size = got;
    if (whole && got > 0) { memset(reply + 3 + got,0,length - got);size = length; }
    if (moves) f->position += got;
    _Put8(0x84);_Put16(size);replySize += size;
    return ENONE;
}

static int _Put(NFILE *f,uint32_t offset,uint16_t length,bool moves) {
    if (f == NULL) return EBADFILE;
    if (f->isDirectory) return EISDIRECTORY;
    if (length > MOST_DATA || at + length > requestSize) return EINVALID;
    const int e = _Write(f,offset,request + at,length);
    if (e == ENONE && moves) f->position = offset + length;
    return e;
}

static int _Seek(NFILE *f) {
    const int32_t offset = (int32_t)_Get32();
    const uint8_t from = _Get8();
    if (f == NULL) return EBADFILE;
    if (f->isDirectory) return EISDIRECTORY;
    if (from > 2) return EINVALID;
    const int64_t to = (from == 0 ? 0 : from == 1 ? (int64_t)f->position : (int64_t)f->size) + offset;
    if (to < 0 || to > 0xFFFFFFFFLL) return EINVALID;
    f->position = (uint32_t)to;
    _Put8(0x89);_Put32(f->position);
    return ENONE;
}

// *******************************************************************************************
//
//                                         Requests
//
// *******************************************************************************************

/**
 * @brief      Start a session.
 *
 * @return     false if it isn't NHACP at all : there is no reply.
 */
static bool _Hello(int s,bool *crc) {
    if (_Get8() != 'A' || _Get8() != 'C' || _Get8() != 'P') return false;
    const uint16_t version = _Get16(),options = _Get16();
    *crc = (options & 1) != 0;
    if (s != 0 && s != 0xFF) { _Error(EINVALID);return true; }
    if (version == 0) { _Error(EINVALID);return true; }
    if (version > 1 || (options & 0xFFFE) != 0) { _Error(ENOTSUPPORTED);return true; }
    if (s == 0) for (int i = 0;i < SESSIONS;i++) _EndSession(i);                    // The NABU has been started again
    else {
        for (s = 1;s < SESSIONS && session[s].active;s++) {}
        if (s == SESSIONS) { _Error(ETOOMANYSESSIONS);return true; }
    }
    session[s].active = true;session[s].crc = *crc;
    LOG("Adaptor : NHACP session %d",s);
    _Put8(0x80);_Put8(s);_Put16(1);_PutString("NABU EMULATOR",255);
    return true;
}

/**
 * @brief      Do a request, in a session that is open. The reply is left in the buffer.
 */
static void _Do(int s,uint8_t type) {
    NFILE *f;
    uint32_t offset;
    uint16_t length;
    int error = ENONE;
    if (type != 0x04 && type != 0x06) ADPFileFlush();                               // RetroNET's changes are seen here
    switch (type) {
        case 0x01:                                                                  // Open
            error = _Open(s);break;

        case 0x02:                                                                  // Read from an offset
            f = _File(s);offset = _Get32();length = _Get16();
            error = _Get(f,offset,length,false,false);
            break;

        case 0x03:                                                                  // Write to an offset
            f = _File(s);offset = _Get32();length = _Get16();
            _Done(_Put(f,offset,length,false));
            break;

        case 0x04:                                                                  // Date and time
            _Put8(0x85);_PutNow();break;

        case 0x05:                                                                  // Close
            f = _File(s);
            if (f != NULL) _CloseFile(f);
            break;

        case 0x06: {                                                                // What an error means
            const uint16_t code = _Get16();
            const uint8_t most = _Get8();
            _Put8(0x82);_Put16(code);_PutString(errorText[code < ERRORS ? code : 0],most);
            break;
        }

        case 0x07:                                                                  // Read a block
        case 0x08: {                                                                // Write one
            f = _File(s);offset = _Get32();length = _Get16();
            const uint64_t place = (uint64_t)offset * length;
            if (place + length > 0xFFFFFFFFULL) error = EINVALID;
            else if (type == 0x07) error = _Get(f,(uint32_t)place,length,true,false);
            else _Done(_Put(f,(uint32_t)place,length,false));
            break;
        }

        case 0x09:                                                                  // Read on
            f = _File(s);_Get16();length = _Get16();
            error = _Get(f,f == NULL ? 0 : f->position,length,false,true);
            break;

        case 0x0A:                                                                  // Write on
            f = _File(s);_Get16();length = _Get16();
            _Done(_Put(f,f == NULL ? 0 : f->position,length,true));
            break;

        case 0x0B:                                                                  // Seek
            f = _File(s);error = _Seek(f);break;

        case 0x0C: {                                                                // About an open file
            FSOBJECTINFO info;
            f = _File(s);
            if (f == NULL) { error = EBADFILE;break; }
            if (f->isRemote) memset(&info,0,sizeof(info)); else _Status(f->path,&info);
            _PutInformation(&info,f->canWrite,f->size,"",0);
            break;
        }

        case 0x0D:                                                                  // Change its size
            f = _File(s);offset = _Get32();
            _Done(f == NULL ? EBADFILE : f->isDirectory ? EISDIRECTORY : _SetSize(f,offset));
            break;

        case 0x0E:                                                                  // List a directory
            f = _File(s);_Done(_List(f));break;

        case 0x0F: {                                                                // The next of the list
            f = _File(s);
            const uint8_t most = _Get8();
            if (f == NULL) { error = EBADFILE;break; }
            if (f->listNext >= f->listCount) { _Done(ENONE);break; }                // (No more)
            const FSOBJECTINFO *info = &f->list[f->listNext++];
            _PutInformation(info,!info->isProtected,info->size,info->name,most);
            break;
        }

        case 0x10:_Done(_Remove());break;
        case 0x11:_Done(_Rename());break;
        case 0x12:_Done(_MakeDirectory());break;

        case 0xEF:                                                                  // Goodbye
            if (s != 0) _EndSession(s);
            else for (int i = 0;i < SESSIONS;i++) _EndSession(i);
            break;

        default:
            LOG("Adaptor : NHACP request $%02X not known",type);
            error = ENOTSUPPORTED;break;
    }
    if (error != ENONE) _Error(error);
}

/**
 * @brief      8Fh : a request.
 *
 * @return     false if it is not one.
 */
bool ADPNHACPCommand(uint8_t command) {
    if (command != 0x8F) return false;
    uint8_t header[4] = { 0x8F };
    header[1] = ADPGet();header[2] = ADPGet();header[3] = ADPGet();
    const int s = header[1],length = header[2] | (header[3] << 8);
    request = ADPScratch();reply = request + 0x8000;
    for (int i = 0;i < length;i++) {
        const uint8_t b = ADPGet();
        if (i < MOST_REQUEST) request[i] = b;
    }
    if (length == 0 || length > MOST_REQUEST) { LOG("Adaptor : NHACP request of %d bytes",length);return true; }
    const uint8_t type = request[0];
    requestSize = length;replySize = 0;at = 1;
    const bool isHello = (type == 0x00),isOpen = s < SESSIONS && session[s].active;
    bool crc = isHello ? (length >= 9 && (request[6] & 1)) : isOpen && session[s].crc;
    if (crc) {
        requestSize--;
        const uint8_t sent = request[requestSize];
        if (sent != 0 && _CRC(_CRC(0xFF,header,4),request,requestSize) != sent) {
            LOG("Adaptor : NHACP request with a bad CRC");
            return true;                                                            // (It is ignored.)
        }
    }
    if (isHello) { if (!_Hello(s,&crc)) return true; }
    else if (!isOpen) { if (type != 0xEF) _Error(ENOSESSION); }
    else _Do(s,type);
    _SendReply(crc);
    return true;
}

/**
 * @brief      The NABU has been reset, or is starting : end them all.
 */
void ADPNHACPReset(void) {
    for (int i = 0;i < SESSIONS;i++) _EndSession(i);
}
