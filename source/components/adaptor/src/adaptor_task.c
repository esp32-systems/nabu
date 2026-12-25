// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_task.c
//      Purpose :   The adaptor's task : a FreeRTOS task on the board, an SDL thread on the PC
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board the emulation runs on core 0 ; the adaptor goes on core 1, with the sound
//      and USB tasks, below them in priority. Its stack is big enough for HTTPS (phase 8).
//

#include "adaptor_local.h"

#ifdef RUNTIME
#include <SDL3/SDL.h>

static void (*taskFunction)(void);

static int _Thread(void *data) {
    taskFunction();
    return 0;
}

void ADPStartTask(void (*task)(void)) {
    taskFunction = task;
    SDL_DetachThread(SDL_CreateThread(_Thread,"adaptor",NULL));
}

void ADPSleep(int ms) {
    SDL_Delay(ms);
}

#else
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ADAPTOR_TASK_CORE       (1)
#define ADAPTOR_TASK_PRIORITY   (3)
#define ADAPTOR_TASK_STACK      (16384)

static void _Task(void *data) {
    ((void (*)(void))data)();
    vTaskDelete(NULL);
}

void ADPStartTask(void (*task)(void)) {
    xTaskCreatePinnedToCore(_Task,"adaptor",ADAPTOR_TASK_STACK,(void *)task,ADAPTOR_TASK_PRIORITY,NULL,ADAPTOR_TASK_CORE);
}

void ADPSleep(int ms) {
    vTaskDelay(ms / portTICK_PERIOD_MS > 0 ? ms / portTICK_PERIOD_MS : 1);
}
#endif
