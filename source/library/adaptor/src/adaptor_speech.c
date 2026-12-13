// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_speech.c
//      Purpose :   RetroNET speech recognition (F0h) and the audio recorder (F1h) : "no"
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Both use the microphone of the PC the real adaptor runs on. Their NABU side is in
//      DJ Sures' NABU-LIB (RetroNET-Speech.h, RetroNET-AudioRecorder.h ; documents/adaptor.md).
//      There is no microphone here : every request has its arguments read and gets its
//      published reply. Starting either says "unsupported" (02h, "the adaptor's computer
//      cannot do this") ; anything after that says "not initialised". Nothing is heard,
//      every slot is empty, and a sound never starts playing, so the recorder's streaming
//      (after F1h 0Ch) never begins.
//
//      The adaptor's version (BAh 16h) is new enough that programs send these, and they
//      wait for ever for a reply, so each one must be answered in full.
//

#include "adaptor_local.h"

#define SR_ERR_UNSUPPORTED  (0x02)
#define SR_ERR_NOT_INIT     (0x05)
#define SR_NO_PHRASE        (0xFF)

#define AR_ERR_UNSUPPORTED  (0x02)
#define AR_ERR_NOT_INIT     (0x04)
#define AR_NO_SLOT          (0xFF)
#define AR_SILENCE          (0x80)                                                  // A sample : 0-255, 128 the middle

static void _Skip(int n) {
    while (n-- > 0) ADPGet();
}

static void _Repeat(uint8_t b,int n) {
    while (n-- > 0) ADPSend(b);
}

static void _Text64(const char *s) {                                                // 64 bytes of text, 00h padded
    int n = strlen(s);
    ADPSendBlock((const uint8_t *)s,n);_Repeat(0,64-n);
}

/**
 * @brief      Speech recognition : F0h, then a sub-command.
 */
static void _Speech(void) {
    uint8_t sub = ADPGet();
    switch (sub) {
        case 0x00:                                                                  // Init : library version
            ADPGet();
            LOG("Adaptor : speech recognition asked for : not here");
            ADPSend(SR_ERR_UNSUPPORTED);break;
        case 0x01:                                                                  // Stop
        case 0x04:                                                                  // Clear phrases
            ADPSend(SR_ERR_NOT_INIT);break;
        case 0x02:                                                                  // Add a phrase : length, text
            _Skip(ADPGet());ADPSend(SR_NO_PHRASE);break;
        case 0x03:                                                                  // The phrase heard : none
            ADPSend(SR_NO_PHRASE);break;
        case 0x05:                                                                  // Listening, confidence, dictation
        case 0x06:
        case 0x09:
            ADPGet();ADPSend(SR_ERR_NOT_INIT);break;
        case 0x07:                                                                  // Status (8) : off, last none
            _Repeat(0,5);ADPSend(SR_NO_PHRASE);_Repeat(0,2);break;
        case 0x08:                                                                  // Last result (66) : none
            ADPSend(SR_NO_PHRASE);_Repeat(0,1+64);break;
        case 0x0A:                                                                  // Last error
            _Text64("This emulator has no speech recognition");break;
        case 0x0B:                                                                  // A phrase's text : index
            ADPGet();_Repeat(0,64);break;
        default:
            LOG("Adaptor : speech command $F0 $%02X not known",sub);
            break;
    }
}

/**
 * @brief      The audio recorder : F1h, then a sub-command.
 */
static void _Recorder(void) {
    uint8_t sub = ADPGet();
    int n;
    switch (sub) {
        case 0x00:                                                                  // Init : library version, microphone
            _Skip(2);
            LOG("Adaptor : audio recorder asked for : not here");
            ADPSend(AR_ERR_UNSUPPORTED);break;
        case 0x01:                                                                  // Close, stop recording
        case 0x03:
            ADPSend(AR_ERR_NOT_INIT);break;
        case 0x08:                                                                  // Listening, delete, trim silence : one byte
        case 0x0B:
        case 0x16:
            ADPGet();ADPSend(AR_ERR_NOT_INIT);break;
        case 0x09:                                                                  // Copy, append : two slots
        case 0x14:
            _Skip(2);ADPSend(AR_ERR_NOT_INIT);break;
        case 0x02:                                                                  // Record : slot, parameters (12)
            _Skip(1+12);ADPSend(AR_ERR_NOT_INIT);break;
        case 0x0A:                                                                  // Trim : slot, start, end
            _Skip(1+4+4);ADPSend(AR_ERR_NOT_INIT);break;
        case 0x0C:                                                                  // Play : slot, effects (21) ; never starts
            _Skip(1+21);ADPSend(AR_ERR_NOT_INIT);break;
        case 0x0D:                                                                  // Render : from, to, effects (21)
            _Skip(2+21);ADPSend(AR_ERR_NOT_INIT);break;
        case 0x11:                                                                  // Save, load, speak : slot, length, text
        case 0x12:
        case 0x13:
            ADPGet();_Skip(ADPGet());ADPSend(AR_ERR_NOT_INIT);break;

        case 0x04:                                                                  // Status (16) : off, no slot
            _Repeat(0,2);ADPSend(AR_NO_SLOT);_Repeat(0,13);break;
        case 0x05:                                                                  // Meter (2)
            _Repeat(0,2);break;
        case 0x06:                                                                  // A slot (12) : empty
            ADPGet();_Repeat(0,12);break;
        case 0x07:                                                                  // Slots used : none
            _Repeat(0,32);break;
        case 0x0E:                                                                  // Live samples : flags, rate, count
            _Skip(1+2);n = ADPGet16();_Repeat(AR_SILENCE,n);break;
        case 0x0F:                                                                  // A slot's samples : slot, flags, rate, offset, count
            _Skip(1+1+2+4);n = ADPGet16();_Repeat(AR_SILENCE,n);break;
        case 0x10:                                                                  // Peaks : slot, count (0 is 256)
            ADPGet();n = ADPGet();_Repeat(0,n == 0 ? 256 : n);break;
        case 0x15:                                                                  // Last error
            _Text64("This emulator has no microphone");break;
        default:
            LOG("Adaptor : audio recorder command $F1 $%02X not known",sub);
            break;
    }
}

/**
 * @brief      A speech or audio recorder command.
 *
 * @return     false if it is not one.
 */
bool ADPSpeechCommand(uint8_t command) {
    switch (command) {
        case 0xF0:
            _Speech();break;
        case 0xF1:
            _Recorder();break;
        default:
            return false;
    }
    return true;
}
