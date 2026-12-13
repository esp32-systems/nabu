// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      net_http.c
//      Purpose :   HTTP and HTTPS GET on the board
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      esp_http_client, with the ESP-IDF certificate bundle for HTTPS. esp_http_client_perform()
//      follows redirects (cloud.nabu.ca sends HTTP to HTTPS) ; the body is collected by the
//      event handler into a buffer in PSRAM that grows as it comes.
//

#include "net_module.h"
#include <string.h>
#include <stdlib.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"

typedef struct _body {
    uint8_t *data;
    uint32_t size,capacity;
    bool failed;
} BODY;

static esp_err_t _Event(esp_http_client_event_t *event) {
    BODY *b = (BODY *)event->user_data;
    if (event->event_id == HTTP_EVENT_ON_CONNECTED) b->size = 0;                    // (Again, after a redirect.)
    if (event->event_id == HTTP_EVENT_ON_DATA && !b->failed) {
        if (b->size + event->data_len > b->capacity) {
            uint32_t capacity = (b->size + event->data_len) * 2 + 4096;
            uint8_t *bigger = heap_caps_realloc(b->data,capacity,MALLOC_CAP_SPIRAM);
            if (bigger == NULL) { b->failed = true;return ESP_OK; }
            b->data = bigger;b->capacity = capacity;
        }
        memcpy(b->data + b->size,event->data,event->data_len);
        b->size += event->data_len;
    }
    return ESP_OK;
}

bool NETHttpGet(const char *url,uint8_t **data,uint32_t *size,int *status) {
    BODY body = { NULL,0,0,false };
    esp_http_client_config_t config = {
        .url = url,
        .event_handler = _Event,
        .user_data = &body,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .max_redirection_count = 5,
        .buffer_size = 4096,
        .buffer_size_tx = 2048,                                                     // (Long addresses : the weather.)
    };
    *data = NULL;*size = 0;*status = 0;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) return false;
    esp_err_t err = esp_http_client_perform(client);
    *status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (err != ESP_OK || body.failed) {
        free(body.data);
        LOG("HTTP : %s failed (%s)",url,body.failed ? "out of memory" : esp_err_to_name(err));
        return false;
    }
    *data = body.data;*size = body.size;
    return true;
}
