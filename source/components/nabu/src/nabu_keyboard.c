// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nabu_keyboard.c
//      Purpose :   The NABU keyboard (what it sends, not its processor) and the 8251A
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From the NABU Technical Manual's Keyboard Encoding Chart. The keyboard sends single
//      bytes, at 6,992 baud (10 bits a byte : 1.43ms, 5,119 Z80 cycles) :
//
//          00-7F   ASCII. SHIFT and CAPS (letters only) as usual ; CTRL clears bits 5, 6.
//                  DEL is 7Fh, GO (RETURN) 0Dh. These repeat while held (here, the USB
//                  keyboard module's repeat).
//          80, 81  Joystick 1, 2 : the next byte is 101F URDL (A0h + fire 10h, up 08h,
//                  right 04h, down 02h, left 01h). Sent again on any change.
//          94      The "watchdog" : every 3.7 seconds when nothing else is sent.
//          95      Power up or reset.
//          E0-EA   Special keys pressed : right, left, up, down, |||>, <|||, NO, YES, SYM,
//                  PAUSE, TV/NABU. Released : the same + 10h (F0-FA).
//
//      The PC keys for the special keys (documents/plan.md 3.3) : the arrows, Page Down
//      |||>, Page Up <|||, F2 NO, F1 YES, F4 SYM, Pause PAUSE, F3 TV/NABU. Gamepad 1 is
//      joystick 1 and gamepad 2 joystick 2 ; any of a pad's buttons is fire. (hid's WASD
//      stand-in for a missing pad 1 is not used : typing would move the joystick.)
//
//      The 8251A : port 90h the byte received, 91h the status, D1 (RxRDY) set when there is
//      one ; D0 (TxRDY) and D2 (TxEMPTY) always set. Mode and command writes are ignored.
//      A byte received is interrupt line 2 (nabu_machine.c). Bytes wait here until read, one
//      at a time, a byte's time apart : a real 8251A would lose them, but losing keys helps
//      no one.
//

#include "nabu.h"
#include "nabu_local.h"
#include "usb_keycodes.h"

#define QUEUE_SIZE      (64)
#define BYTE_LINES      (23)                                                        // 5,119 cycles : 22.5 lines.
#define WATCHDOG_LINES  (NABU_CPU_HZ / NABU_LINE_CYCLES * 37 / 10)                  // 3.7 seconds

static uint8_t queue[QUEUE_SIZE];
static int queueHead,queueTail;
static uint8_t received;                                                            // In the 8251A,
static bool receivedReady;                                                          // and whether there is one.
static uint8_t lastReceived;                                                        // (The debugger shows it.)
static int gapLines;                                                                // Lines until the next can arrive.
static int watchdogLines;                                                           // Lines until 94h.
static bool capsLock;
static bool wasDown[256];                                                           // USB keys last frame.
static uint8_t joystick[2];                                                         // Last sent, 101FURDL.
static bool waitForUp = false;

void NABUKeyboardWait(void) { waitForUp = true; }

static const uint8_t specialKeys[11] = {                                            // USB codes of E0-EA.
    KEY_RIGHT,KEY_LEFT,KEY_UP,KEY_DOWN,KEY_PAGEDOWN,KEY_PAGEUP,KEY_F2,KEY_F1,KEY_F4,KEY_PAUSE,KEY_F3
};

/**
 * @brief      Queue a byte to be sent.
 */
static void _Send(uint8_t b) {
    int next = (queueHead + 1) % QUEUE_SIZE;
    if (next == queueTail) return;                                                  // Full : lost.
    queue[queueHead] = b;queueHead = next;
}

/**
 * @brief      Reset : 95h, as the keyboard sends at power up.
 */
void NABUKeyboardReset(void) {
    queueHead = queueTail = 0;
    receivedReady = false;received = lastReceived = 0;
    gapLines = BYTE_LINES;watchdogLines = WATCHDOG_LINES;
    capsLock = false;
    for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);
    joystick[0] = joystick[1] = 0xA0;
    while (KBDIsKeyAvailable()) KBDGetKey();
    _Send(0x95);
}

/**
 * @brief      The joystick byte for a gamepad (A0h, nothing pressed, if there is none).
 */
static uint8_t _Joystick(int player) {
    HIDGAMEPAD *pad = HIDReadGamepad(player);
    uint8_t b = 0xA0;
    if (pad == NULL || !pad->connected) return b;
    if (pad->a || pad->b || pad->x || pad->y) b |= 0x10;
    if (pad->dy < 0) b |= 0x08;
    if (pad->dx > 0) b |= 0x04;
    if (pad->dy > 0) b |= 0x02;
    if (pad->dx < 0) b |= 0x01;
    return b;
}

/**
 * @brief      Read the PC's keyboard and gamepads, once a frame : what the NABU keyboard
 *             would send is queued. (Not while the debugger has the keyboard.)
 *
 * @param[in]  active  false while the debugger is showing : keys are thrown away.
 */
void NABUKeyboardFrame(bool active) {
    if (waitForUp) {                                                                // The menu's keys are still down.
        waitForUp = false;
        for (int i = 0;i < 256;i++) waitForUp |= KBDIsUSBKeyDown(i);
        active = false;
    }
    if (!active) {
        while (KBDIsKeyAvailable()) KBDGetKey();
        for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);
        return;
    }
    for (int i = 0;i < 11;i++) {                                                    // Special keys, pressed and released.
        bool down = KBDIsUSBKeyDown(specialKeys[i]);
        if (down != wasDown[specialKeys[i]]) _Send(0xE0 + i + (down ? 0 : 0x10));
    }
    if (KBDIsUSBKeyDown(KEY_CAPSLOCK) && !wasDown[KEY_CAPSLOCK]) capsLock = !capsLock;
    for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);

    while (KBDIsKeyAvailable()) {                                                   // ASCII keys.
        uint8_t c = KBDGetKey();
        if (c == KBD_BACKSPACE) c = 0x7F;                                           // DEL
        if (capsLock && c >= 'a' && c <= 'z') c -= 0x20;
        if (c < 0x80) _Send(c);
    }
    for (int j = 0;j < 2;j++) {                                                     // Joysticks.
        uint8_t b = _Joystick(j);
        if (b != joystick[j]) { _Send(0x80 + j);_Send(b);joystick[j] = b; }
    }
}

/**
 * @brief      Send bytes, as if from the keyboard (the control link's TYPE).
 */
void NABUKeyboardSend(const uint8_t *bytes,int count) {
    while (count-- > 0) _Send(*bytes++);
}

/**
 * @return     How many bytes there are still to send.
 */
int NABUKeyboardLeft(void) {
    return (queueHead - queueTail + QUEUE_SIZE) % QUEUE_SIZE + (receivedReady ? 1 : 0);
}

/**
 * @brief      Are there bytes still to send ?
 */
bool NABUKeyboardBusy(void) {
    return queueHead != queueTail || receivedReady;
}

/**
 * @brief      Type text, as if from the keyboard (tests : main.c's -type). "\r" is GO,
 *             "\xNN" any byte.
 */
void NABUKeyboardType(const char *text) {
    while (*text != '\0') {
        if (text[0] == '\\' && text[1] == 'r') { _Send(0x0D);text += 2; }
        else if (text[0] == '\\' && text[1] == 'x' && isxdigit(text[2]) && isxdigit(text[3])) {
            char hex[3] = { text[2],text[3],'\0' };                               // \xNN : any byte (E2 : up
            _Send((uint8_t)strtol(hex,NULL,16));text += 4;                          // pressed, F2 released ...)
        }
        else _Send((uint8_t)*text++);
    }
}

/**
 * @brief      A display line's time has passed : the next byte arrives, or the watchdog.
 */
void NABUKeyboardLine(void) {
    if (gapLines > 0) gapLines--;
    if (queueHead == queueTail) {                                                   // Idle : the watchdog.
        if (--watchdogLines <= 0) { _Send(0x94);watchdogLines = WATCHDOG_LINES; }
    }
    if (!receivedReady && gapLines == 0 && queueHead != queueTail) {
        received = lastReceived = queue[queueTail];queueTail = (queueTail + 1) % QUEUE_SIZE;
        receivedReady = true;
        gapLines = BYTE_LINES;watchdogLines = WATCHDOG_LINES;
    }
}

uint8_t NABUKeyboardLast(void) {
    return lastReceived;
}

/**
 * @brief      Is there a byte waiting (interrupt line 2) ?
 */
bool NABUKeyboardReady(void) {
    return receivedReady;
}

/**
 * @brief      Read the 8251A : port 90h (data) or 91h (status).
 */
uint8_t NABUKeyboardRead(int port) {
    if (port & 1) return 0x05 | (receivedReady ? 0x02 : 0);
    receivedReady = false;
    return received;
}
