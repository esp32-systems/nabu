// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_retronet.c
//      Purpose :   RetroNET : sending each command to its part
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      RetroNET (DJ Sures' "NABU RetroNET Command Protocol Specification", and
//      documents/adaptor.md) has no framing : each command's bytes, and its reply, are known
//      from the command. So a command not known here cannot be skipped ; it is logged.
//
//          A3h-B6h, DCh-DDh        The file store                  adaptor_files.c
//          D0h-D8h                 TCP                             adaptor_tcp.c
//          BAh                     Adaptor control                 adaptor_control.c
//          DAh-DBh, DEh-DFh        Printer, punch, CP/M drives     adaptor_control.c
//          EFh, F2h                Multiplayer, plugins            adaptor_multiplayer.c
//          F0h, F1h                Speech, the audio recorder      adaptor_speech.c
//

#include "adaptor_local.h"

static uint8_t *scratch = NULL;

/**
 * @brief      64K the commands can use (only while one runs).
 */
uint8_t *ADPScratch(void) {
    return scratch;
}

void ADPRetroNETInitialise(void) {
    scratch = malloc(ADP_SCRATCH_SIZE);
}

/**
 * @brief      The NABU has been reset : close everything.
 */
void ADPRetroNETReset(void) {
    ADPFileReset();
    ADPTCPReset();
}

/**
 * @brief      Nothing from the NABU : time to write files out.
 */
void ADPRetroNETIdle(void) {
    ADPFileIdle();
}

/**
 * @brief      A RetroNET command.
 *
 * @return     false if it is not one.
 */
bool ADPRetroNET(uint8_t command) {
    if (scratch == NULL) return false;
    return ADPFileCommand(command) || ADPTCPCommand(command) || ADPControlCommand(command) ||
           ADPMultiplayerCommand(command) || ADPSpeechCommand(command);
}

/**
 * @brief      Get a web page or file, whole.
 *
 * @param[in]  url   Its address
 * @param      data  Its bytes (to free), or NULL
 * @param      size  Its size
 *
 * @return     true if it was got (status 200).
 */
bool ADPHttpGet(const char *url,uint8_t **data,uint32_t *size) {
    int status = 0;
    *data = NULL;*size = 0;
    if (!NETIsUp()) { LOG("Adaptor : no network for %s",url);return false; }
    if (!NETHttpGet(url,data,size,&status)) { LOG("Adaptor : could not get %s",url);return false; }
    if (status != 200) {
        LOG("Adaptor : %s gave %d",url,status);
        free(*data);*data = NULL;*size = 0;
        return false;
    }
    return true;
}

static void (*settingsCallback)(void) = NULL;

void ADPSetSettingsCallback(void (*callback)(void)) {
    settingsCallback = callback;
}

/**
 * @brief      The NABU has changed a setting (the weather's location) : it should be saved.
 */
void ADPSettingsChanged(void) {
    if (settingsCallback != NULL) settingsCallback();
}
