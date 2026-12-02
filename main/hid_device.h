#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef enum {
    HID_EVT_MOVE = 0,
    HID_EVT_CLICK,
    HID_EVT_BUTTON_DOWN,
    HID_EVT_BUTTON_UP,
    HID_EVT_DRAG,
    HID_EVT_WHEEL,
    HID_EVT_TYPE,
    HID_EVT_KEY_COMBO,
} hid_event_type_t;

#define HID_BTN_LEFT   0x01
#define HID_BTN_RIGHT  0x02
#define HID_BTN_MIDDLE 0x04

#define HID_TEXT_MAX 128

typedef struct {
    hid_event_type_t type;
    int16_t dx;             // MOVE / DRAG: relative X delta
    int16_t dy;             // MOVE / DRAG: relative Y delta
    uint8_t button;         // CLICK / DOWN / UP / DRAG: HID_BTN_*
    uint8_t count;          // CLICK: number of clicks
    uint16_t steps;         // DRAG: number of intermediate moves
    char text[HID_TEXT_MAX];// TYPE / KEY_COMBO payload
} hid_event_t;

esp_err_t hid_device_init(void);
QueueHandle_t hid_get_event_queue(void);
bool hid_enqueue(const hid_event_t *event, TickType_t timeout);
