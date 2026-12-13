// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_menu.c
//      Purpose :   The menu (F12) : the channel, programs to load, speed, the LD H,H break
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      F12 opens it, over the display, and the NABU stops (and is silent) while it is open.
//      It lists the channels (the four NABU cycles, DJ's Playground, a headless menu to
//      choose any program in the cloud.nabu.ca catalogue, and none), then the .nabu files in
//      nabu/programs on the storage.
//
//          Up, down, Page Up, Page Down    Move
//          Return                          Choose : a channel (the NABU is reset, and it is
//                                          remembered in NABU.CFG), or load a program
//          F                               Flat out, or the NABU's speed
//          B                               LD H,H stops in the debugger, or does not
//          R                               Reset the NABU
//          F12                             Close it
//
//      It is drawn with the debugger's 5 x 7 font, three times the size. It follows the
//      C128 emulator's menu.
//

#include "nabu.h"
#include "nabu_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"
#include <strings.h>

#define COLUMNS         (60)                                                        // Characters across
#define ROWS            (20)                                                        // and down
#define LIST_TOP        (6)                                                         // The list's first row
#define LIST_ROWS       (ROWS - LIST_TOP - 2)
#define SCALE           (3)
#define CELL_W          (6 * SCALE)
#define CELL_H          (9 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_W)
#define BOX_HEIGHT      ((ROWS + 2) * CELL_H)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define MAX_ENTRIES     (128)
#define PROGRAM_DIRECTORY "nabu/programs"

#define COLOUR_BORDER   (0x5455ED)                                                  // (The TMS9918A's blues,
#define COLOUR_PAPER    (0x2121C8)
#define COLOUR_INK      (0xFFFFFF)                                                  // white,
#define COLOUR_TITLE    (0xD4C154)                                                  // and yellow.)

extern uint8_t debuggerFont[];                                                      // 5 x 7, $20-$7F, a byte a column

typedef struct {
    char text[COLUMNS + 1];                                                         // As shown
    char channel[64];                                                               // A channel, or
    char file[FS_MAXFILENAMESIZE + 1];                                              // a program to load.
    bool isChannel;
} ENTRY;

static const char *channels[][2] = {
    { "NABU Network '84, cycle 1","cycle 1 raw" },
    { "NABU Network '84, cycle 2","cycle 2 raw" },
    { "NABU Network '86, cycle 3","cycle 3 raw" },
    { "NABU Network '83, cycle 4","cycle 4 raw" },
    { "DJ's Playground cycle","cycle DJ raw" },
    { "Headless menu : every program in the catalogue","DJ HEADLESS 2024.04.02.NABU" },
    { "None : only segments on the storage","" },
};

static bool open = false;
static bool releasing = false;                                                      // Closed : waiting for the keys to go up
static bool fast = false;
static ENTRY *entries = NULL;
static int entryCount,selected,top;
static bool wasDown[256];
static char text[ROWS][COLUMNS + 1];
static bool inverse[ROWS];

bool NABUIsFast(void) {
    return fast;
}

// *******************************************************************************************
//
//                                         The list
//
// *******************************************************************************************

static int _Compare(const void *a,const void *b) {
    return strcasecmp(((const ENTRY *)a)->text,((const ENTRY *)b)->text);
}

static void _MakeList(void) {
    entryCount = 0;
    for (unsigned i = 0;i < sizeof(channels) / sizeof(channels[0]);i++) {
        ENTRY *e = &entries[entryCount++];
        snprintf(e->text,sizeof(e->text)," %s",channels[i][0]);
        snprintf(e->channel,sizeof(e->channel),"%s",channels[i][1]);
        e->isChannel = true;
        if (strcmp(ADPGetChannel(),e->channel) == 0) selected = entryCount - 1;
    }
    int first = entryCount;
    int32_t h = FSOpenDirectory(PROGRAM_DIRECTORY);
    if (h >= 0) {
        FSOBJECTINFO info;
        int32_t err;
        while (entryCount < MAX_ENTRIES && ((err = FSReadDirectory(h,&info)) == 0 || err == FSERR_BADNAME)) {
            int n = strlen(info.name);
            if (err != 0 || info.isDirectory || n < 6 || strcasecmp(info.name + n - 5,".nabu") != 0) continue;
            ENTRY *e = &entries[entryCount++];
            snprintf(e->text,sizeof(e->text)," Load %.52s",info.name);
            snprintf(e->file,sizeof(e->file),"%s/%.100s",PROGRAM_DIRECTORY,info.name);
            e->isChannel = false;
        }
        FSCloseDirectory(h);
    }
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,const char *s) {
    memset(text[row],' ',COLUMNS);text[row][COLUMNS] = '\0';
    int n = strlen(s);
    memcpy(text[row],s,n > COLUMNS ? COLUMNS : n);
}

static void _DrawCharacter(uint8_t *fb,int col,int row,char c,uint32_t ink,uint32_t paper) {
    if (c < 0x20 || c > 0x7F) c = '?';
    const uint8_t *glyph = debuggerFont + (c - 0x20) * 5;
    int x = BOX_X + (col + 1) * CELL_W,y = BOX_Y + (row + 1) * CELL_H;
    uint8_t inkBytes[3] = { ink & 0xFF,(ink >> 8) & 0xFF,ink >> 16 };
    uint8_t paperBytes[3] = { paper & 0xFF,(paper >> 8) & 0xFF,paper >> 16 };
    for (int line = 0;line < CELL_H;line++) {
        int fontRow = line / SCALE - 1;                                             // (A line above, one below.)
        uint8_t *p = fb + (y + line) * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL;
        for (int i = 0;i < CELL_W;i++) {
            int fontCol = i / SCALE;
            bool set = fontRow >= 0 && fontRow < 7 && fontCol < 5 && (glyph[fontCol] & (1 << fontRow));
            const uint8_t *k = set ? inkBytes : paperBytes;
            *p++ = k[0];*p++ = k[1];*p++ = k[2];
        }
    }
}

static void _Draw(void) {
    char line[160],network[64];
    _Print(0,"NABU PC emulator : the menu");
    const char *channel = ADPGetChannel();
    snprintf(line,sizeof(line),"Channel : %s",channel[0] == '\0' ? "none" : channel);
    _Print(1,line);
    NETDescribe(network,sizeof(network));
    snprintf(line,sizeof(line),"Network : %s",network);
    _Print(2,line);
    snprintf(line,sizeof(line),"Speed : %s    LD H,H break : %s",fast ? "flat out" : "the NABU's",z80.ldhhBreak ? "on" : "off");
    _Print(3,line);
    snprintf(line,sizeof(line),"Weather : %s",ADPGetWeatherLocation()[0] == '\0' ? "(not set)" : ADPGetWeatherLocation());
    _Print(4,line);
    _Print(5,"");
    memset(inverse,0,sizeof(inverse));
    if (selected < top) top = selected;
    if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
    for (int i = 0;i < LIST_ROWS;i++) {
        int n = top + i;
        _Print(LIST_TOP + i,n < entryCount ? entries[n].text : "");
        inverse[LIST_TOP + i] = (n == selected);
    }
    _Print(ROWS - 2,"");
    _Print(ROWS - 1,"RETURN choose  F speed  B break  R reset  F12 close");
    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {
        for (int col = 0;col < COLUMNS;col++) {
            uint32_t ink = (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = COLOUR_PAPER;
            if (inverse[row]) { uint32_t t = ink;ink = paper;paper = t; }
            _DrawCharacter(fb,col,row,text[row][col],ink,paper);
        }
    }
    DSPFlush(BOX_Y,BOX_HEIGHT);
}

// *******************************************************************************************
//
//                                     Keys and choosing
//
// *******************************************************************************************

static bool _Pressed(uint8_t key) {                                                 // Newly down
    bool down = KBDIsUSBKeyDown(key);
    bool pressed = down && !wasDown[key];
    wasDown[key] = down;
    return pressed;
}

static void _Close(void) {
    open = false;releasing = true;
    SNDMute(fast);                                                                  // (Real time : sound again.)
    NABUSkipDrawing(false);
    NABURedrawAll();
}

/**
 * @brief      Load a .nabu file from the storage, and run it.
 */
bool NABUQuickloadFile(const char *name) {
    int32_t h = FSOpen((char *)name);
    if (h < 0) { LOG("Quickload : cannot open %s",name);return false; }
    const uint32_t most = 0x10000;                                                  // (NABUQuickload checks the size.)
    uint8_t *data = malloc(most);
    int32_t size = (data == NULL) ? -1 : FSRead(h,data,most);
    FSClose(h);
    bool ok = size > 0 && NABUQuickload(data,(uint32_t)size);
    if (ok) LOG("Quickload : %s, %d bytes",name,(int)size);
    else LOG("Quickload : %s cannot be loaded (%d bytes)",name,(int)size);
    free(data);
    return ok;
}

static void _Choose(void) {
    ENTRY *e = &entries[selected];
    if (e->isChannel) {
        ADPSetChannel(e->channel);
        NABUSaveSettings();
        LOG("Channel : \"%s\"",e->channel);
        NABUReset();
        _Close();
    } else if (NABUQuickloadFile(e->file)) {
        _Close();
    }
}

/**
 * @brief      Open the menu (F12 does).
 */
bool NABUMenuOpen(void) {
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) return false;
    open = true;
    SNDMute(true);
    NABUSkipDrawing(true);
    for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);                    // Only keys pressed from now.
    selected = top = 0;
    _MakeList();
    _Draw();
    return true;
}

/**
 * @brief      The menu : opened by F12. Call it each time round the main loop.
 *
 * @return     true if it is open : the NABU should not run.
 */
bool NABUMenuUpdate(void) {
    NABUSettingsUpdate();
    if (releasing) {                                                                // So the NABU doesn't get them.
        releasing = KBDIsUSBKeyDown(KEY_ENTER) || KBDIsUSBKeyDown(KEY_KPENTER) || KBDIsUSBKeyDown(KEY_F12) ||
                    KBDIsUSBKeyDown(KEY_R) || KBDIsUSBKeyDown(KEY_F) || KBDIsUSBKeyDown(KEY_B);
        if (releasing) return true;
    }
    if (!open) return _Pressed(KEY_F12) && NABUMenuOpen();
    int was = selected;
    bool redraw = false;
    if (_Pressed(KEY_UP) && selected > 0) selected--;
    if (_Pressed(KEY_DOWN) && selected < entryCount - 1) selected++;
    if (_Pressed(KEY_PAGEUP)) selected = (selected > LIST_ROWS) ? selected - LIST_ROWS : 0;
    if (_Pressed(KEY_PAGEDOWN)) selected = (selected + LIST_ROWS < entryCount) ? selected + LIST_ROWS : entryCount - 1;
    if (_Pressed(KEY_F)) { fast = !fast;redraw = true; }
    if (_Pressed(KEY_B)) { z80.ldhhBreak = !z80.ldhhBreak;NABUSaveSettings();redraw = true; }
    if (_Pressed(KEY_R)) { NABUReset();_Close(); }
    if (_Pressed(KEY_ENTER) || _Pressed(KEY_KPENTER)) _Choose();
    if (open && _Pressed(KEY_F12)) _Close();
    if (open && (redraw || selected != was)) _Draw();
    return true;
}
