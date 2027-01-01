// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, and the emulator's settings.
//      Date :      23rd December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the NABU's display, and the NABU stops (and is
//      silent) while it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Print Screen, or Escape         Close it
//
//      Keys come from the keyboard's handler, and the NABU doesn't see one that closed it until it
//      has gone up. F12 is the same as Print Screen. Its font is common's.
//      The commit the emulator was built from (commit.cmake) is in the frame, bottom right.
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "nabu_module.h"
#include "adaptor_module.h"
#include "hcca_module.h"
#include "ay8910_module.h"
#include "network_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

#define COLUMNS         (MEN_COLUMNS)                                               // Characters across
#define ROWS            (MEN_ROWS)                                                  // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (22)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of files
#define MAX_ENTRIES     (256)
#define SCALE           (3)                                                         // Pixel size
#define CELL_W          (6 * SCALE)                                                 // A character's size : 5 x 7, and gaps
#define CELL_H          (9 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_W)                                    // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_H)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)

#define COLOUR_BORDER   (0x33BBCC)
#define COLOUR_PAPER    (0x222266)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFFF11)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool redraw = false;                                                         // The NABU's display does too.
static int selected = 0;
static bool browsing = false;                                                       // Choosing a file
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount = 0,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "/software/nabu/programs";
static NETSTATE networkState;                                                       // When it was last drawn
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is

/**
 * @brief      A list that would start at the top of the storage starts in the computer's own directory, if there is one.
 */
static void _StartAtHome(void) {
    FSOBJECTINFO info;
    if (strcmp(directory,"/") == 0 && FSStatus("/software/nabu",&info) >= 0 && info.isDirectory) strcpy(directory,"/software/nabu");
}

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _Reset(void) { MENClose();NABUReset(); }

/**
 * @return     The next of some values, round from the last to the first. (The command line can give others.)
 */
static int _Next(const int *values,int count,int now,int direction) {
    int n = 0;
    while (n < count && values[n] != now) n++;
    return values[(n >= count) ? 0 : (n + direction + count) % count];
}
#define NEXT(v,now,d)   _Next(v,(int)(sizeof(v) / sizeof(v[0])),now,d)

static void _Speed(char *buffer,int size) {
    if (NABUGetSpeed() == 0) snprintf(buffer,size,"Turbo"); else snprintf(buffer,size,"%d times",NABUGetSpeed());
    if (NABUGetSpeed() == 1) snprintf(buffer,size,"Normal");
}

static void _ChangeSpeed(int direction) {
    static const int speeds[] = { 1,2,4,8,0 };                                      // Times ; 0 is flat out
    NABUSetSpeed(NEXT(speeds,NABUGetSpeed(),direction));
}

//
//      The network : off, its address, or why it hasn't one. (It is redrawn if that changes.)
//
static void _Network(char *buffer,int size) {
    static const char *states[] = { "Off","Not working","No cable","No address yet" };
    networkState = NETGetState();
    snprintf(buffer,size,"%s",(networkState == NET_READY) ? NETGetAddress() : states[networkState]);
}

static void _ChangeNetwork(int direction) { (void)direction;NETSetOn(!NETIsOn()); }
static void _Zone(char *buffer,int size) { snprintf(buffer,size,"%s",NETGetZoneName()); }
static void _ChangeZone(int direction) { NETSetZone((NETGetZone() + direction + NET_ZONES) % NET_ZONES); }
static void _Quick(char *buffer,int size) { snprintf(buffer,size,"%s",HCCAGetQuick() ? "Quickly" : "As it was"); }
static void _ChangeQuick(int direction) { (void)direction;HCCASetQuick(!HCCAGetQuick()); }
static void _ROM(char *buffer,int size) { snprintf(buffer,size,"%s",NABUGetLargeROM() ? "8K" : "4K"); }

static void _ChangeROM(int direction) {
    (void)direction;
    if (!NABUHasLargeROM()) { _Say("There is no nabu8k.rom in /systems/roms/nabu");return; }
    NABUSetLargeROM(!NABUGetLargeROM());
    _Say("It is used from the next reset");
}

//
//      The adaptor's server, that others can connect to the NABU by. 5001 is as good as any.
//
static void _ServerPort(char *buffer,int size) {
    if (ADPGetServerPort() == 0) snprintf(buffer,size,"Off"); else snprintf(buffer,size,"Port %d",ADPGetServerPort());
}
static void _ChangeServer(int direction) { (void)direction;ADPSetServerPort(ADPGetServerPort() == 0 ? 5001 : 0); }
static void _Break(char *buffer,int size) { snprintf(buffer,size,"%s",NABUGetBreak() ? "On" : "Off"); }
static void _ChangeBreak(int direction) { (void)direction;NABUSetBreak(!NABUGetBreak()); }
static void _Weather(char *buffer,int size) { snprintf(buffer,size,"%s",ADPGetWeatherLocation()[0] == '\0' ? "Not set" : ADPGetWeatherLocation()); }
static void _SetWeather(void) { _Say("The NABU's weather program sets it"); }

//
//      The channels that are in the list. The headless menu is a program that can choose any other.
//
static const char *channels[][2] = {
    { "Network '83 (cycle 4)","cycle 4 raw" },
    { "Network '84 (cycle 1)","cycle 1 raw" },
    { "Network '84 (cycle 2)","cycle 2 raw" },
    { "Network '86 (cycle 3)","cycle 3 raw" },
    { "DJ's Playground","cycle DJ raw" },
    { "Any program (the headless menu)","DJ HEADLESS 2024.04.02.NABU" },
    { "None : only what is on the storage","" }
};
#define CHANNELS        ((int)(sizeof(channels) / sizeof(channels[0])))

static void _Channel(char *buffer,int size) {
    snprintf(buffer,size,"%s",ADPGetChannel()[0] == '\0' ? "None" : ADPGetChannel());
}

static bool programs = false;                                                       // Choosing a program, not a channel

static void _BrowseChannels(void);
static void _BrowsePrograms(void);

static const ITEM items[] = {
    { "Reset",NULL,NULL,_Reset },
    { NULL,NULL,NULL,NULL },
    { "Channel",_Channel,NULL,_BrowseChannels },
    { "Load a program",NULL,NULL,_BrowsePrograms },
    { NULL,NULL,NULL,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Programs load",_Quick,_ChangeQuick,NULL },
    { "ROM",_ROM,_ChangeROM,NULL },
    { "Network",_Network,_ChangeNetwork,NULL },
    { "Server",_ServerPort,_ChangeServer,NULL },
    { "Time zone",_Zone,_ChangeZone,NULL },
    { "Weather",_Weather,NULL,_SetWeather },
    { "Stop at LD H,H",_Break,_ChangeBreak,NULL },
    { NULL,NULL,NULL,NULL },
    { "Close",NULL,NULL,MENClose }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                               Choosing a channel, or a program
//
// *******************************************************************************************

//
//      For a program, it lists the directories, then the .nabu files.
//
static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsListed(const char *name) {
    const int n = strlen(name);
    return n > 5 && strcasecmp(name + n - 5,".nabu") == 0;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsListed(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static bool _MakeRoom(void) {
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) _Say("There is no memory for it");
    return entries != NULL;
}

static void _BrowseChannels(void) {
    if (!_MakeRoom()) return;
    browsing = true;programs = false;
    entryCount = entry = top = 0;
    for (int i = 0;i < CHANNELS;i++) {
        if (strcmp(channels[i][1],ADPGetChannel()) == 0) entry = i;
        _AddEntry(channels[i][0],false);
    }
}

static void _BrowsePrograms(void) {
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (!_MakeRoom()) return;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) strcpy(directory,"/"); else FSCloseDirectory(h);                     // (It isn't there.)
    _StartAtHome();
    browsing = programs = true;
    _ReadDirectory();
}

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (!programs) {                                                                // The NABU starts again with it.
        ADPSetChannel(channels[entry][1]);
        settingsChanged = true;
        MENClose();NABUReset();
        return;
    }
    if (entryCount == 0) return;
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    if (!NABUQuickloadFile(name)) { _Say("It can't be loaded");return; }
    MENClose();
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E) ? '?' - 0x20 : c - 0x20) * 5;
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_H) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_W) * DSP_BYTES_PER_PIXEL;
    for (int line = 0;line < CELL_H;line++) {
        const int y = line / SCALE - 1;                                             // (A gap above it)
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_W;i++) {
            const int x = i / SCALE;
            const uint32_t colour = (y >= 0 && y < 7 && x < 5 && (glyph[x] & (1 << y))) ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    if (browsing) {
        _Print(0,(COLUMNS - 7) / 2,programs ? "Program" : "Channel");
        if (programs) _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
    } else _Print(0,(COLUMNS - 7) / 2,"NABU PC");
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    _Print(ROWS - 1,0,browsing ? "RETURN chooses, ESC goes back" : "RETURN or arrows change, ESC closes");

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == MENGetSelected();
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t colour = isOther ? COLOUR_OTHER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,ink = lit ? COLOUR_PAPER : colour,paper = lit ? colour : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_H,CELL_H);
    }
    if (!drawBox) return;
    const char *commit = NABUBuildCommit();                                           // In the frame's bottom edge, on the right
    int start = COLUMNS + 1 - (int)strlen(commit);
    for (int i = 0;commit[i] != '\0';i++) _DrawCharacter(fb,start + i,ROWS,commit[i],COLOUR_PAPER,COLOUR_BORDER);
    DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

bool MENIsOpen(void) { return open; }

/**
 * @brief      Open it, if the debugger isn't showing.
 */
void MENOpen(void) {
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) return;
    #endif
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    SNDMute(true);
}

void MENClose(void) {
    if (!open) return;
    open = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    NABUKeyboardWait();
    AYClearSound();
    NABUStartClock();                                                               // (Which makes sound again.)
    NABURedrawAll();
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,0);DSPFlush(BOX_Y,BOX_HEIGHT); }
    if (NABUIsPaused()) NABURunFrames(1);                                               // (Or it would stay black.)
}

/**
 * @brief      Draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the NABU is stopped.
 */
bool MENUpdate(void) {
    if (open && !browsing && NETGetState() != networkState) changed = true;
    if (!open || !changed) return open;
    changed = false;
    _Draw();
    return true;
}

/**
 * @brief      What it is showing, for control.py.
 *
 * @return     A row of COLUMNS characters.
 */
const char *MENGetText(int row) {
    MENUpdate();
    return text[row];
}

int MENGetSelected(void) { return FIRST_ROW + (browsing ? entry - top : selected); }

/**
 * @brief      A key, when a list of files is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;break;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // The first name with that letter, or the next
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key has been pressed.
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it was for the menu.
 */
bool MENKey(uint8_t code) {
    if (code == KEY_SYSRQ || code == KEY_F12) {
        if (open) MENClose(); else MENOpen();
        return true;
    }
    if (!open) return false;
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    changed = true;message[0] = '\0';
    if (browsing) { _BrowseKey(code);return true; }
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL);
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_ESC:
            MENClose();break;
    }
    return true;
}
