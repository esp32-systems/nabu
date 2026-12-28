// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_files.c
//      Purpose :   RetroNET's file store
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The NABU's files are in ADP_STORE_DIRECTORY on the storage, with upper case names (as
//      the real adaptor's). A name may have a drive ("A:"), "\" or "/" between directories ;
//      the drive is ignored, and ".." is not allowed, so nothing outside the store can be
//      reached. A name starting http:// or https:// is downloaded instead, and kept in memory
//      while it is open : changes to it are not kept.
//
//      An open file is held whole in memory : NABU files are small. A changed file is written
//      back when it is closed, when the NABU is reset, when the NABU has sent nothing for
//      half a second, and before any command that uses a name (so those see it).
//
//      Commands with a handle (A4h-A7h, A9h-ACh, B0h, B4h-B6h, DCh-DDh) are given a reply of
//      the right size if the handle is not open : -1, or nothing to read.
//
//      DFh is two things in NABU-LIB : a file's size is changed, with its handle, or a CP/M drive is
//      copied, with its letter. A handle over 40h isn't likely, so that is what it goes by.
//
//      The printer (DAh) and punch (DBh) bytes are added to PRINTER.TXT and PUNCH.TXT in the
//      store, written as changed files are.
//
//      The FileDetails reply is 83 bytes : the size (int32 : -1 a directory, -2 not there),
//      created and modified (year word, month, day, hour, minute, second), the name's length
//      (64 at most) and the name, without its directory. The storage keeps no times here, so
//      both are now.
//

#include "adaptor_local.h"
#include <time.h>

#define HANDLES         (255)                                                       // 0-254 : FFh means "choose one"
#define MAX_PATH        (192)
#define MAX_LIST        (512)                                                       // Entries in a directory list.
#define FLUSH_MS        (500)

typedef struct _handle {
    char path[MAX_PATH];                                                            // On the storage, or the URL.
    bool remote;
    uint8_t *data;
    uint32_t size,capacity;
    uint32_t position;                                                              // For B5h, B6h.
    bool dirty;
} HANDLE;

typedef struct _listed {
    bool isDirectory;
    uint32_t size;
    char name[65];
} LISTED;

static HANDLE *handles[HANDLES];
static LISTED *list = NULL;                                                         // The last B1h's list.
static int listCount = 0;
static uint32_t lastChange = 0;
static HANDLE *printer[2];                                                          // Printer, punch

// *******************************************************************************************
//
//                                         Names
//
// *******************************************************************************************

bool ADPIsURL(const char *name) {
    return strncasecmp(name,"http://",7) == 0 || strncasecmp(name,"https://",8) == 0;
}

/**
 * @brief      A NABU file name to a path on the storage.
 *
 * @return     false if it is not allowed.
 */
bool ADPFilePath(const char *name,char *path,int size) {
    if (strncasecmp(name,"FILE:",5) == 0) name += 5;
    if (name[0] != '\0' && name[1] == ':') name += 2;                               // A drive.
    char clean[MAX_PATH];
    int n = 0;
    for (;*name != '\0' && n < MAX_PATH - 1;name++) {
        char c = (*name == '\\') ? '/' : toupper((unsigned char)*name);
        if (c == '/' && (n == 0 || clean[n-1] == '/')) continue;                    // No leading or double /
        clean[n++] = c;
    }
    while (n > 0 && clean[n-1] == '/') n--;
    clean[n] = '\0';
    if (strstr(clean,"..") != NULL) return false;
    snprintf(path,size,n == 0 ? "%s" : "%s/%s",ADP_STORE_DIRECTORY,clean);
    return true;
}

// *******************************************************************************************
//
//                                    The storage
//
// *******************************************************************************************

static bool _IsDirectory(char *path) {
    int32_t d = FSOpenDirectory(path);
    if (d < 0) return false;
    FSCloseDirectory(d);
    return true;
}

/**
 * @brief      Load a file whole.
 *
 * @return     false if there is no such file. (*data may be NULL for an empty one.)
 */
static bool _Load(char *path,uint8_t **data,uint32_t *size,uint32_t *capacity) {
    *data = NULL;*size = *capacity = 0;
    int32_t h = FSOpen(path);
    if (h < 0) return false;
    while (true) {
        if (*size + 4096 > *capacity) {
            uint8_t *more = realloc(*data,*capacity + 16384);
            if (more == NULL) break;
            *data = more;*capacity += 16384;
        }
        int32_t got = FSRead(h,*data + *size,4096);
        if (got <= 0) break;
        *size += got;
    }
    FSClose(h);
    return true;
}

/**
 * @brief      Make the directories a path's file goes in.
 */
void ADPMakeDirectories(const char *path) {
    char partial[MAX_PATH];
    for (int i = 0;path[i] != '\0' && i < MAX_PATH - 1;i++) {
        if (path[i] == '/') {
            memcpy(partial,path,i);partial[i] = '\0';
            if (!_IsDirectory(partial)) FSCreateDirectory(partial);
        }
    }
}

static bool _Save(char *path,const uint8_t *data,uint32_t size) {
    ADPMakeDirectories(path);
    if (FSCreate(path) < 0) { LOG("Adaptor : cannot create %s",path);return false; }
    int32_t h = FSOpen(path);
    if (h < 0) return false;
    bool ok = (size == 0) || FSWrite(h,(void *)data,size) == (int32_t)size;
    FSClose(h);
    if (!ok) LOG("Adaptor : cannot write %s",path);
    return ok;
}

/**
 * @brief      Find a file or directory : its size, or -1 a directory, -2 not there.
 */
static int32_t _Size(char *path) {
    if (_IsDirectory(path)) return -1;
    int32_t h = FSOpen(path);
    if (h < 0) return -2;
    uint8_t buffer[512];
    int32_t size = 0,got;
    while ((got = FSRead(h,buffer,sizeof(buffer))) > 0) size += got;
    FSClose(h);
    return size;
}

// *******************************************************************************************
//
//                                         Handles
//
// *******************************************************************************************

static void _Flush(HANDLE *h) {
    if (h->dirty && !h->remote) _Save(h->path,h->data,h->size);
    h->dirty = false;
}

void ADPFileFlush(void) {
    for (int i = 0;i < HANDLES;i++) if (handles[i] != NULL) _Flush(handles[i]);
    for (int i = 0;i < 2;i++) if (printer[i] != NULL) _Flush(printer[i]);
}

static void _Close(int n) {
    if (handles[n] == NULL) return;
    _Flush(handles[n]);
    free(handles[n]->data);free(handles[n]);
    handles[n] = NULL;
}

static HANDLE *_Handle(void) {                                                      // Reads the handle byte.
    uint8_t n = ADPGet();
    return (n < HANDLES) ? handles[n] : NULL;
}

/**
 * @brief      Make room for a file to be the given size.
 */
static bool _Room(HANDLE *h,uint32_t size) {
    if (size <= h->capacity) return true;
    uint32_t capacity = (size + 4095) & ~4095;
    uint8_t *more = realloc(h->data,capacity);
    if (more == NULL) { LOG("Adaptor : no memory for a file of %u bytes",(unsigned)size);return false; }
    h->data = more;h->capacity = capacity;
    return true;
}

static void _Changed(HANDLE *h) {
    h->dirty = true;
    lastChange = COMClock();
}

/**
 * @brief      Read a data block (a length word, then the bytes) into the scratch area.
 *
 * @return     Its length.
 */
static uint16_t _GetData(void) {
    uint16_t length = ADPGet16();
    uint8_t *s = ADPScratch();
    for (int i = 0;i < length;i++) s[i] = ADPGet();
    return length;
}

/**
 * @brief      Overwrite part of a file, making it longer if need be.
 */
static void _Replace(HANDLE *h,uint32_t offset,const uint8_t *data,uint16_t length);

/**
 * @brief      DAh, DBh : a byte to the printer or punch.
 */
static void _Print(int n,uint8_t c) {
    if (printer[n] == NULL) {                                                       // Open it the first time.
        HANDLE *h = calloc(1,sizeof(HANDLE));
        if (h == NULL) return;
        ADPFilePath(n == 0 ? "PRINTER.TXT" : "PUNCH.TXT",h->path,sizeof(h->path));
        _Load(h->path,&h->data,&h->size,&h->capacity);
        printer[n] = h;
    }
    _Replace(printer[n],printer[n]->size,&c,1);
}

static void _Replace(HANDLE *h,uint32_t offset,const uint8_t *data,uint16_t length) {
    if (!_Room(h,offset + length)) return;
    if (offset > h->size) memset(h->data + h->size,0,offset - h->size);
    memcpy(h->data + offset,data,length);
    if (offset + length > h->size) h->size = offset + length;
    _Changed(h);
}

/**
 * @brief      Send a read's reply : the length (a word), then the bytes.
 */
static void _SendRead(const uint8_t *data,uint32_t size,uint32_t offset,uint16_t length) {
    uint32_t n = (offset >= size) ? 0 : size - offset;
    if (n > length) n = length;
    ADPSend16(n);
    ADPSendBlock(data + offset,n);
}

// *******************************************************************************************
//
//                                       File details
//
// *******************************************************************************************

static void _SendDetails(int32_t size,const char *pathOrName) {
    uint8_t d[83];
    memset(d,0,sizeof(d));
    d[0] = size & 0xFF;d[1] = (size >> 8) & 0xFF;d[2] = (size >> 16) & 0xFF;d[3] = (size >> 24) & 0xFF;
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    for (int i = 4;i <= 11;i += 7) {
        d[i] = (t->tm_year + 1900) & 0xFF;d[i+1] = (t->tm_year + 1900) >> 8;
        d[i+2] = t->tm_mon + 1;d[i+3] = t->tm_mday;
        d[i+4] = t->tm_hour;d[i+5] = t->tm_min;d[i+6] = t->tm_sec;
    }
    const char *name = strrchr(pathOrName,'/');
    name = (name == NULL) ? pathOrName : name + 1;
    if (size == -2 || *name == '\0') name = "\\";
    int n = strlen(name);
    if (n > 64) n = 64;
    d[18] = n;memcpy(d + 19,name,n);
    ADPSendBlock(d,sizeof(d));
}

/**
 * @brief      Wildcard match (* and ?), case ignored.
 */
bool ADPFileMatch(const char *pattern,const char *name) {
    if (*pattern == '\0') return *name == '\0';
    if (*pattern == '*') return ADPFileMatch(pattern + 1,name) || (*name != '\0' && ADPFileMatch(pattern,name + 1));
    if (*name == '\0') return false;
    if (*pattern != '?' && toupper((unsigned char)*pattern) != toupper((unsigned char)*name)) return false;
    return ADPFileMatch(pattern + 1,name + 1);
}

/**
 * @brief      B1h : make the list of a directory, directories first.
 */
static int _List(char *path,const char *wildcard,uint8_t flags) {
    if (list == NULL) list = malloc(sizeof(LISTED) * MAX_LIST);
    listCount = 0;
    if (list == NULL) return 0;
    if (wildcard[0] == '\0' || strcmp(wildcard,"*.*") == 0) wildcard = "*";      // (*.* : everything, as Windows)
    for (int pass = 0;pass < 2;pass++) {
        if ((flags & (pass == 0 ? 2 : 1)) == 0) continue;
        int32_t d = FSOpenDirectory(path);
        if (d < 0) return listCount;
        FSOBJECTINFO info;
        while (listCount < MAX_LIST && FSReadDirectory(d,&info) >= 0) {
            if (info.name[0] == '.' || info.isDirectory != (pass == 0)) continue;
            if (!ADPFileMatch(wildcard,info.name)) continue;
            LISTED *l = &list[listCount++];
            l->isDirectory = info.isDirectory;l->size = info.size;
            memcpy(l->name,info.name,64);l->name[64] = '\0';
        }
        FSCloseDirectory(d);
    }
    return listCount;
}

// *******************************************************************************************
//
//                                        Text lines
//
// *******************************************************************************************

/**
 * @brief      Find a line of a text file (as .NET's ReadAllLines : \n, \r\n or \r ends one).
 *
 * @param[in]  line   The line wanted (0 first), or -1 to count them
 * @param      start  Where it starts
 * @param      length Its length
 *
 * @return     The number of lines, if counting ; else true if it was found.
 */
static int _Lines(HANDLE *h,int line,uint32_t *start,uint32_t *length) {
    int count = 0;
    uint32_t i = 0;
    while (i < h->size) {
        uint32_t s = i;
        while (i < h->size && h->data[i] != '\n' && h->data[i] != '\r') i++;
        if (count == line) { *start = s;*length = i - s;return true; }
        count++;
        if (i < h->size && h->data[i] == '\r') i++;                                // \r, \n or \r\n
        else if (i < h->size && h->data[i] == '\n') { i++;continue; }
        if (i < h->size && h->data[i] == '\n') i++;
    }
    return (line < 0) ? count : false;
}

// *******************************************************************************************
//
//                                       The commands
//
// *******************************************************************************************

/**
 * @brief      A3h : open a file.
 */
static void _Open(void) {
    char name[MAX_PATH],path[MAX_PATH];
    ADPGetString(name,sizeof(name));
    ADPGet16();                                                                     // Flags : files can always be written.
    uint8_t wanted = ADPGet();
    ADPFileFlush();
    int n = (wanted < HANDLES && handles[wanted] == NULL) ? wanted : -1;
    for (int i = 0;i < HANDLES && n < 0;i++) if (handles[i] == NULL) n = i;
    HANDLE *h = (n < 0) ? NULL : calloc(1,sizeof(HANDLE));
    if (h == NULL) { ADPSend(0xFF);return; }
    h->remote = ADPIsURL(name);
    if (h->remote) {
        snprintf(h->path,sizeof(h->path),"%s",name);
        if (!ADPHttpGet(name,&h->data,&h->size)) { free(h);ADPSend(0xFF);return; }
        h->capacity = h->size;
        LOG("Adaptor : downloaded %s, %u bytes",name,(unsigned)h->size);
    } else {
        if (!ADPFilePath(name,h->path,sizeof(h->path))) { free(h);ADPSend(0xFF);return; }
        if (!_IsDirectory(h->path) && !_Load(h->path,&h->data,&h->size,&h->capacity)) {
            h->dirty = true;                                                        // A new, empty file.
        }
    }
    handles[n] = h;
    ADPSend(n);
}

/**
 * @brief      AEh, AFh : copy or move.
 */
static void _CopyMove(bool move) {
    char a[MAX_PATH],b[MAX_PATH],from[MAX_PATH],to[MAX_PATH];
    ADPGetString(a,sizeof(a));ADPGetString(b,sizeof(b));
    bool replace = (ADPGet() & 1) != 0;
    if (!ADPFilePath(a,from,sizeof(from)) || !ADPFilePath(b,to,sizeof(to))) return;
    if (_Size(to) != -2) {
        if (!replace) return;
        FSDelete(to);
    }
    if (move) {
        ADPMakeDirectories(to);
        if (FSRename(from,to) < 0) LOG("Adaptor : cannot move %s",from);
        return;
    }
    uint8_t *data;uint32_t size,capacity;
    if (_Load(from,&data,&size,&capacity)) {
        _Save(to,data,size);
        free(data);
    }
}

/**
 * @brief      A file store command.
 *
 * @return     false if it is not one.
 */
bool ADPFileCommand(uint8_t command) {
    char name[MAX_PATH],path[MAX_PATH];
    HANDLE *h;
    uint32_t offset;
    uint16_t length;

    if ((command < 0xA3 || command > 0xB6) && command != 0xDC && command != 0xDD &&
                    command != 0xDF && command != 0xE7 && command != 0xE8 &&
                    (command < 0xEA || command > 0xEC) && command != 0xDA && command != 0xDB) return false;
    switch (command) {
        case 0xA3:                                                                  // Open
            _Open();break;

        case 0xA4:                                                                  // Size of a handle
            h = _Handle();
            ADPSend32(h == NULL ? (uint32_t)-1 : h->size);
            break;

        case 0xA5:                                                                  // Read
            h = _Handle();offset = ADPGet32();length = ADPGet16();
            if (h == NULL) ADPSend16(0);
            else _SendRead(h->data,h->size,offset,length);
            break;

        case 0xA7:                                                                  // Close
            offset = ADPGet();
            if (offset < HANDLES) _Close(offset);
            break;

        case 0xA8:                                                                  // Size of a name
            ADPGetString(name,sizeof(name));
            ADPFileFlush();
            ADPSend32(ADPFilePath(name,path,sizeof(path)) ? (uint32_t)_Size(path) : (uint32_t)-2);
            break;

        case 0xA9:                                                                  // Append
            h = _Handle();length = _GetData();
            if (h != NULL) _Replace(h,h->size,ADPScratch(),length);
            break;

        case 0xAA:                                                                  // Insert
            h = _Handle();offset = ADPGet32();length = _GetData();
            if (h != NULL && _Room(h,h->size + length)) {
                if (offset > h->size) offset = h->size;
                memmove(h->data + offset + length,h->data + offset,h->size - offset);
                memcpy(h->data + offset,ADPScratch(),length);
                h->size += length;
                _Changed(h);
            }
            break;

        case 0xAB:                                                                  // Delete bytes
            h = _Handle();offset = ADPGet32();length = ADPGet16();
            if (h != NULL && offset < h->size) {
                if (offset + length > h->size) length = h->size - offset;
                memmove(h->data + offset,h->data + offset + length,h->size - offset - length);
                h->size -= length;
                _Changed(h);
            }
            break;

        case 0xAC:                                                                  // Replace
            h = _Handle();offset = ADPGet32();length = _GetData();
            if (h != NULL) _Replace(h,offset,ADPScratch(),length);
            break;

        case 0xAD:                                                                  // Delete a file
            ADPGetString(name,sizeof(name));
            if (!ADPFilePath(name,path,sizeof(path))) break;
            for (int i = 0;i < HANDLES;i++) {                                       // Close it first.
                if (handles[i] != NULL && strcmp(handles[i]->path,path) == 0) { handles[i]->dirty = false;_Close(i); }
            }
            ADPFileFlush();
            if (_IsDirectory(path)) FSDeleteDirectory(path);
            else FSDelete(path);
            break;

        case 0xAE:                                                                  // Copy
        case 0xAF:                                                                  // Move
            ADPFileFlush();
            _CopyMove(command == 0xAF);
            break;

        case 0xB0:                                                                  // Empty
            h = _Handle();
            if (h != NULL) { h->size = h->position = 0;_Changed(h); }
            break;

        case 0xB1: {                                                                // List a directory
            char wildcard[64];
            ADPGetString(name,sizeof(name));ADPGetString(wildcard,sizeof(wildcard));
            uint8_t flags = ADPGet();
            ADPFileFlush();
            ADPSend16(ADPFilePath(name,path,sizeof(path)) ? _List(path,wildcard,flags) : 0);
            break;
        }

        case 0xB2:                                                                  // An item of the list
            offset = ADPGet16();
            if ((int)offset >= listCount) _SendDetails(-2,"");
            else _SendDetails(list[offset].isDirectory ? -1 : (int32_t)list[offset].size,list[offset].name);
            break;

        case 0xB3:                                                                  // Details of a name
            ADPGetString(name,sizeof(name));
            ADPFileFlush();
            if (!ADPFilePath(name,path,sizeof(path))) _SendDetails(-2,"");
            else _SendDetails(_Size(path),path);
            break;

        case 0xB4:                                                                  // Details of a handle
            h = _Handle();
            if (h == NULL) _SendDetails(-2,"");
            else _SendDetails(h->remote || !_IsDirectory(h->path) ? (int32_t)h->size : -1,h->path);
            break;

        case 0xB5:                                                                  // Read on
            h = _Handle();length = ADPGet16();
            if (h == NULL) { ADPSend16(0);break; }
            if (h->position > h->size) h->position = h->size;
            _SendRead(h->data,h->size,h->position,length);
            h->position += (h->size - h->position < length) ? h->size - h->position : length;
            break;

        case 0xB6: {                                                                // Seek
            h = _Handle();
            int32_t to = (int32_t)ADPGet32();
            uint8_t from = ADPGet();
            if (h == NULL) { ADPSend32(0);break; }
            int64_t p = (from == 1) ? to : (from == 2) ? (int64_t)h->position + to : (int64_t)h->size - to;
            if (p < 0) p = 0;
            if (p > h->size) p = h->size;
            h->position = (uint32_t)p;
            ADPSend32(h->position);
            break;
        }

        case 0xDC:                                                                  // Count lines
            h = _Handle();
            ADPSend16(h == NULL ? 0 : _Lines(h,-1,&offset,&offset));
            break;

        case 0xDD: {                                                                // A line
            h = _Handle();length = ADPGet16();
            uint32_t start,size;
            if (h != NULL && _Lines(h,length,&start,&size)) _SendRead(h->data,start + size,start,0xFFFF);
            else ADPSend16(0);
            break;
        }

        case 0xDF:                                                                  // Change its size
            offset = ADPGet();
            if (offset >= 'A') { ADPSendString("CP/M drives are not in this emulator",127);break; }
            h = handles[offset];length = ADPGet16();
            if (ADPGet() == 1 && h != NULL) offset = (length > h->size) ? 0 : h->size - length;     // (Cut off the end)
            else offset = length;
            if (h == NULL || !_Room(h,offset)) { ADPSend16(0);break; }
            if (offset > h->size) memset(h->data + h->size,0,offset - h->size);
            h->size = offset;_Changed(h);
            ADPSend16(offset & 0xFFFF);
            break;

        case 0xEA:                                                                  // Make a directory
        case 0xEB:                                                                  // Delete one
        case 0xEC:                                                                  // Is there one ?
            ADPGetString(name,sizeof(name));
            ADPFileFlush();
            if (!ADPFilePath(name,path,sizeof(path))) { ADPSend(0);break; }
            if (command == 0xEA) { ADPMakeDirectories(path);if (!_IsDirectory(path)) FSCreateDirectory(path); }
            if (command == 0xEB && strcmp(path,ADP_STORE_DIRECTORY) != 0 && _IsDirectory(path)) FSRemove(path);
            ADPSend(_IsDirectory(path) != (command == 0xEB));
            break;

        case 0xDA:                                                                  // Printer
        case 0xDB:                                                                  // Punch
            _Print(command - 0xDA,ADPGet());
            break;

        case 0xE7: {                                                                // Read a name
            ADPGetString(name,sizeof(name));
            offset = ADPGet32();length = ADPGet16();
            ADPFileFlush();
            uint8_t *data;uint32_t size,capacity;
            if (ADPFilePath(name,path,sizeof(path)) && _Load(path,&data,&size,&capacity)) {
                _SendRead(data,size,offset,length);
                free(data);
            } else ADPSend16(0);
            break;
        }

        case 0xE8: {                                                                // Replace in a name
            ADPGetString(name,sizeof(name));
            offset = ADPGet32();length = _GetData();
            ADPFileFlush();
            HANDLE t;
            memset(&t,0,sizeof(t));
            if (ADPFilePath(name,t.path,sizeof(t.path))) {
                _Load(t.path,&t.data,&t.size,&t.capacity);
                _Replace(&t,offset,ADPScratch(),length);
                _Flush(&t);
                free(t.data);
            }
            break;
        }

        default:
            return false;
    }
    return true;
}

/**
 * @brief      The NABU has been reset : close every file.
 */
void ADPFileReset(void) {
    for (int i = 0;i < HANDLES;i++) _Close(i);
    listCount = 0;
}

/**
 * @brief      Write changed files, once the NABU has been quiet for a while.
 */
void ADPFileIdle(void) {
    if (lastChange != 0 && COMClock() - lastChange > FLUSH_MS) {
        ADPFileFlush();
        lastChange = 0;
    }
}
