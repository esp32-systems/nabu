// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_control.c
//      Purpose :   RetroNET's adaptor control (BAh), and CP/M drives (DEh, DFh)
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      BAh, then a sub-command (documents/adaptor.md) :
//
//          00h 01h 0Dh             categories : count, name, description
//          18h-1Eh                 a category's programs : count, name, choose, description,
//                                  author, icon colours, icon pattern
//          07h 0Bh 0Ch             the newest news : content, title, date
//          0Eh-13h                 news by number (0 the oldest) : count, content, title,
//                                  date, icon colours, icon pattern
//          0Ah                     the adaptor's log : empty here
//          14h                     the adaptor's OS (0 Windows, 1 macOS, 2 Linux, 99 other)
//          15h                     the date and time, in a .NET format ("" : the default)
//          16h                     the adaptor's version ; 17h is there a newer one (no)
//          23h                     the version as a number (2026120700)
//          20h-22h                 the weather : adaptor_weather.c
//
//      20h-23h are not in the specification ; they are in NABU-LIB's RetroNET-IAControl.h.
//
//      The catalogue (filesV3.json) and news (News.json) come from cloud.nabu.ca when first
//      asked for, and are kept. Strings are cut to the sizes in DJ Sures' NABU-LIB, so they
//      fit the NABU's buffers. "Choose" (1Ah) makes that program, or cycle, the channel :
//      the NABU loads it when it next asks for segment 000001.
//
//      The version given is the real adaptor's whose protocol this follows (ADP_VERSION), so
//      programs that check it work.
//

#include "adaptor_local.h"
#include <time.h>

#define ADP_VERSION     "2026.12.07.00"
#define ADP_VERSION_NUMBER (2026120700UL)
#define CATALOGUE_URL   "https://cloud.nabu.ca/HomeBrew/titles/filesV3.json"
#define NEWS_URL        "https://cloud.nabu.ca/News.json"

typedef struct _program {
    char *title,*fileName,*description,*author;
    uint8_t colour[32],pattern[32];
} PROGRAM;

typedef struct _category {
    char *title,*description;
    int count;
    PROGRAM *program;
} CATEGORY;

typedef struct _news {
    char *title,*content,*date;
    uint8_t colour[32],pattern[32];
} NEWS;

static CATEGORY *category = NULL;
static int categoryCount = 0;
static NEWS *news = NULL;
static int newsCount = 0;

// *******************************************************************************************
//
//                                  The catalogue and news
//
// *******************************************************************************************

static char *_Copy(const char *s) {
    char *c = malloc(strlen(s) + 1);
    if (c != NULL) strcpy(c,s);
    return c;
}

/**
 * @brief      Base64 to bytes (32 of them, the rest zero).
 */
static void _Base64(const char *s,uint8_t *out) {
    static const char *letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t bits = 0;
    int count = 0,n = 0;
    memset(out,0,32);
    for (;*s != '\0' && *s != '=' && n < 32;s++) {
        const char *f = strchr(letters,*s);
        if (f == NULL) continue;
        bits = (bits << 6) | (f - letters);count += 6;
        if (count >= 8) { count -= 8;out[n++] = (bits >> count) & 0xFF; }
    }
}

static JSONNODE *_Fetch(const char *url) {
    uint8_t *data;
    uint32_t size;
    if (!ADPHttpGet(url,&data,&size)) return NULL;
    uint8_t *text = realloc(data,size + 1);                                         // (Room for the '\0'.)
    if (text == NULL) { free(data);return NULL; }
    text[size] = '\0';
    JSONNODE *root = JSONParse((char *)text);
    free(text);
    return root;
}

static int _Count(JSONNODE *array) {
    int n = 0;
    for (JSONNODE *c = (array == NULL) ? NULL : array->child;c != NULL;c = c->next) n++;
    return n;
}

static bool _Catalogue(void) {
    if (category != NULL) return true;
    JSONNODE *root = _Fetch(CATALOGUE_URL);
    JSONNODE *items = JSONGet(root,"Items");
    int count = _Count(items);
    category = calloc(count + 1,sizeof(CATEGORY));
    if (category == NULL) { JSONFree(root);return false; }
    int total = 0;
    for (JSONNODE *c = items == NULL ? NULL : items->child;c != NULL;c = c->next) {
        CATEGORY *k = &category[categoryCount++];
        k->title = _Copy(JSONText(c,"Title"));k->description = _Copy(JSONText(c,"Description"));
        JSONNODE *files = JSONGet(c,"Files");
        k->program = calloc(_Count(files) + 1,sizeof(PROGRAM));
        for (JSONNODE *f = files == NULL ? NULL : files->child;f != NULL && k->program != NULL;f = f->next) {
            PROGRAM *p = &k->program[k->count++];
            p->title = _Copy(JSONText(f,"Title"));p->fileName = _Copy(JSONText(f,"Filename"));
            p->description = _Copy(JSONText(f,"Description"));p->author = _Copy(JSONText(f,"Author"));
            _Base64(JSONText(f,"IconTileColor"),p->colour);
            _Base64(JSONText(f,"IconTilePattern"),p->pattern);
        }
        total += k->count;
    }
    JSONFree(root);
    LOG("Adaptor : the catalogue, %d categories, %d programs",categoryCount,total);
    return true;
}

static bool _News(void) {
    if (news != NULL) return true;
    JSONNODE *root = _Fetch(NEWS_URL);
    JSONNODE *items = JSONGet(root,"NewsItems");
    news = calloc(_Count(items) + 1,sizeof(NEWS));
    if (news == NULL) { JSONFree(root);return false; }
    for (JSONNODE *c = items == NULL ? NULL : items->child;c != NULL;c = c->next) {
        NEWS *n = &news[newsCount++];
        n->title = _Copy(JSONText(c,"Title"));n->content = _Copy(JSONText(c,"Content"));
        n->date = _Copy(JSONText(c,"Published"));
        if (n->date != NULL && strlen(n->date) > 10) n->date[10] = '\0';           // yyyy-mm-dd
        _Base64(JSONText(c,"IconTileColor"),n->colour);
        _Base64(JSONText(c,"IconTilePattern"),n->pattern);
    }
    JSONFree(root);
    LOG("Adaptor : the news, %d items",newsCount);
    return true;
}

static CATEGORY *_Category(uint8_t n) {
    _Catalogue();
    return (n < categoryCount) ? &category[n] : NULL;
}

static PROGRAM *_Program(void) {                                                    // Reads category, program.
    CATEGORY *k = _Category(ADPGet());
    uint16_t n = ADPGet16();
    return (k != NULL && n < k->count) ? &k->program[n] : NULL;
}

static NEWS *_NewsItem(int n) {
    _News();
    return (n >= 0 && n < newsCount) ? &news[n] : NULL;
}

static void _SendLong(const char *s,int most) {                                     // A word length, then the text.
    int n = (s == NULL) ? 0 : strlen(s);
    if (n > most) n = most;
    ADPSend16(n);ADPSendBlock((const uint8_t *)s,n);
}

static void _Send32(const uint8_t *b) {                                             // An icon, or zeros.
    static const uint8_t none[32];
    ADPSendBlock(b == NULL ? none : b,32);
}

// *******************************************************************************************
//
//                                      Date and time
//
// *******************************************************************************************

/**
 * @brief      The time, in a .NET custom format (yyyy MMMM dd HH hh mm ss tt and so on).
 */
static void _DateTime(const char *format,char *out,int size) {
    static const char *days[] = { "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday" };
    static const char *months[] = { "January","February","March","April","May","June","July",
                                    "August","September","October","November","December" };
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (*format == '\0') format = "M/d/yyyy h:mm:ss tt";                            // .NET's default
    int n = 0;
    out[0] = '\0';
    while (*format != '\0' && n < size - 16) {
        char c = *format;
        int run = 1;
        while (format[run] == c) run++;
        int h12 = (t->tm_hour % 12 == 0) ? 12 : t->tm_hour % 12;
        char *o = out + n;
        switch (c) {
            case 'y': n += (run <= 2) ? sprintf(o,"%02d",t->tm_year % 100) : sprintf(o,"%04d",t->tm_year + 1900);break;
            case 'M': n += (run >= 4) ? sprintf(o,"%s",months[t->tm_mon]) : (run == 3) ? sprintf(o,"%.3s",months[t->tm_mon]) :
                                    sprintf(o,run == 2 ? "%02d" : "%d",t->tm_mon + 1);break;
            case 'd': n += (run >= 4) ? sprintf(o,"%s",days[t->tm_wday]) : (run == 3) ? sprintf(o,"%.3s",days[t->tm_wday]) :
                                    sprintf(o,run == 2 ? "%02d" : "%d",t->tm_mday);break;
            case 'H': n += sprintf(o,run >= 2 ? "%02d" : "%d",t->tm_hour);break;
            case 'h': n += sprintf(o,run >= 2 ? "%02d" : "%d",h12);break;
            case 'm': n += sprintf(o,run >= 2 ? "%02d" : "%d",t->tm_min);break;
            case 's': n += sprintf(o,run >= 2 ? "%02d" : "%d",t->tm_sec);break;
            case 'f': n += sprintf(o,"%.*s",run > 7 ? 7 : run,"0000000");break;
            case 't': n += sprintf(o,"%.*s",run >= 2 ? 2 : 1,t->tm_hour < 12 ? "AM" : "PM");break;
            case 'z': {
                #if defined(RUNTIME) && !defined(_WIN32)
                long offset = t->tm_gmtoff / 60;
                #else
                long offset = 0;
                #endif
                char sign = offset < 0 ? '-' : '+';
                if (offset < 0) offset = -offset;
                n += (run >= 3) ? sprintf(o,"%c%02ld:%02ld",sign,offset / 60,offset % 60) :
                                  sprintf(o,run == 2 ? "%c%02ld" : "%c%ld",sign,offset / 60);
                break;
            }
            case '\'': case '"': {                                                  // A quoted literal
                const char *end = strchr(format + 1,c);
                int length = (end == NULL) ? (int)strlen(format + 1) : end - format - 1;
                if (length > size - 16 - n) length = size - 16 - n;
                memcpy(o,format + 1,length);n += length;
                run = (end == NULL) ? (int)strlen(format) : end - format + 1;
                break;
            }
            case '\\':
                if (format[1] != '\0') { out[n++] = format[1];run = 2; }
                else run = 1;
                break;
            default:
                for (int i = 0;i < run;i++) out[n++] = c;
                break;
        }
        out[n] = '\0';
        format += run;
    }
}

// *******************************************************************************************
//
//                                         Commands
//
// *******************************************************************************************

static void _Control(void) {
    uint8_t sub = ADPGet();
    CATEGORY *k;
    PROGRAM *p;
    NEWS *n;
    char buffer[96];
    switch (sub) {
        case 0x00:                                                                  // Categories
            _Catalogue();ADPSend(categoryCount);break;
        case 0x01:
            k = _Category(ADPGet());ADPSendString(k == NULL ? "" : k->title,64);break;
        case 0x0D:
            k = _Category(ADPGet());ADPSendString(k == NULL ? "" : k->description,255);break;

        case 0x18:                                                                  // Programs
            k = _Category(ADPGet());ADPSend16(k == NULL ? 0 : k->count);break;
        case 0x19:
            p = _Program();ADPSendString(p == NULL ? "" : p->title,64);break;
        case 0x1A:
            p = _Program();
            if (p != NULL) {
                LOG("Adaptor : channel \"%s\" (%s)",p->title,p->fileName);
                ADPSetChannel(p->fileName);
            }
            break;
        case 0x1B:
            p = _Program();ADPSendString(p == NULL ? "" : p->description,255);break;
        case 0x1C:
            p = _Program();ADPSendString(p == NULL ? "" : p->author,16);break;
        case 0x1D:
            p = _Program();_Send32(p == NULL ? NULL : p->colour);break;
        case 0x1E:
            p = _Program();_Send32(p == NULL ? NULL : p->pattern);break;

        case 0x07:                                                                  // The newest news
            _News();n = _NewsItem(newsCount - 1);_SendLong(n == NULL ? "" : n->content,512);break;
        case 0x0B:
            _News();n = _NewsItem(newsCount - 1);ADPSendString(n == NULL ? "" : n->title,64);break;
        case 0x0C:
            _News();n = _NewsItem(newsCount - 1);ADPSendString(n == NULL ? "" : n->date,20);break;

        case 0x0E:                                                                  // News by number
            _News();ADPSend(newsCount > 255 ? 255 : newsCount);break;
        case 0x0F:
            n = _NewsItem(ADPGet());_SendLong(n == NULL ? "" : n->content,512);break;
        case 0x10:
            n = _NewsItem(ADPGet());ADPSendString(n == NULL ? "" : n->title,64);break;
        case 0x11:
            n = _NewsItem(ADPGet());ADPSendString(n == NULL ? "" : n->date,20);break;
        case 0x12:
            n = _NewsItem(ADPGet());_Send32(n == NULL ? NULL : n->colour);break;
        case 0x13:
            n = _NewsItem(ADPGet());_Send32(n == NULL ? NULL : n->pattern);break;

        case 0x0A:                                                                  // The log : none
            ADPSend16(0);break;

        case 0x14:                                                                  // OS
            #if defined(RUNTIME) && defined(_WIN32)
            ADPSend(0);
            #elif defined(RUNTIME) && defined(__APPLE__)
            ADPSend(1);
            #elif defined(RUNTIME)
            ADPSend(2);
            #else
            ADPSend(99);
            #endif
            break;
        case 0x15: {                                                                // Date and time
            char format[64];
            ADPGetString(format,sizeof(format));
            _DateTime(format,buffer,64);
            ADPSendString(buffer,64);
            break;
        }
        case 0x16:                                                                  // Version
            ADPSendString(ADP_VERSION,14);break;
        case 0x17:
            ADPSend(0);break;

        case 0x23:                                                                  // Version as a number
            ADPSend32(ADP_VERSION_NUMBER);break;

        default:
            if (!ADPWeatherCommand(sub)) LOG("Adaptor : control command $BA $%02X not known",sub);
            break;
    }
}

/**
 * @brief      An adaptor control command (and CP/M drives).
 *
 * @return     false if it is not one.
 */
bool ADPControlCommand(uint8_t command) {
    switch (command) {
        case 0xBA:
            _Control();break;
        case 0xDE:                                                                  // Build, extract a CP/M drive
        case 0xDF:
            ADPGet();
            ADPSendString("CP/M drives are not in this emulator",127);
            break;
        default:
            return false;
    }
    return true;
}
