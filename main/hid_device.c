#include <string.h>
#include <strings.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "class/hid/hid_device.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "hid_device.h"
#include "usb_descriptors.h"

static const char *TAG = "hid_device";

#define HID_REPORT_ID_KEYBOARD 1
#define HID_REPORT_ID_MOUSE    2

typedef struct {
    uint8_t modifier;
    uint8_t reserved;
    uint8_t keycode[6];
} keyboard_report_t;

static QueueHandle_t s_hid_queue = NULL;

// ---------- TinyUSB callbacks ----------

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance)
{
    (void)instance;
    return hid_report_descriptor;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen)
{
    (void)instance; (void)report_id; (void)report_type; (void)buffer; (void)reqlen;
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t report_type,
                           const uint8_t *buffer, uint16_t bufsize)
{
    (void)instance; (void)report_id; (void)report_type; (void)buffer; (void)bufsize;
}

// ---------- low-level report helpers ----------

static bool wait_hid_ready(TickType_t timeout_ms)
{
    TickType_t start = xTaskGetTickCount();
    while (!tud_hid_ready()) {
        if ((xTaskGetTickCount() - start) > pdMS_TO_TICKS(timeout_ms)) {
            return false;
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    return true;
}

static bool send_mouse(uint8_t buttons, int8_t dx, int8_t dy, int8_t wheel)
{
    if (!wait_hid_ready(1000)) {
        ESP_LOGW(TAG, "mouse report not ready");
        return false;
    }
    // Use TinyUSB's canonical mouse report helper: it emits the full
    // 5-byte payload (buttons, x, y, wheel, pan) that matches
    // TUD_HID_REPORT_DESC_MOUSE. A 4-byte struct is silently dropped by hosts.
    return tud_hid_mouse_report(HID_REPORT_ID_MOUSE, buttons, dx, dy, wheel, 0);
}

static bool send_keyboard(uint8_t modifier, uint8_t key)
{
    if (!wait_hid_ready(1000)) {
        ESP_LOGW(TAG, "keyboard report not ready");
        return false;
    }
    keyboard_report_t report = {0};
    report.modifier = modifier;
    report.keycode[0] = key;
    return tud_hid_report(HID_REPORT_ID_KEYBOARD, &report, sizeof(report));
}

static void keyboard_press_release(uint8_t modifier, uint8_t key)
{
    send_keyboard(modifier, key);
    vTaskDelay(pdMS_TO_TICKS(20));
    send_keyboard(0, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
}

// ---------- ASCII / combo mapping ----------

static void ascii_to_key(char c, uint8_t *modifier, uint8_t *key)
{
    *modifier = 0;
    *key = 0;

    if (c >= 'a' && c <= 'z') {
        *key = HID_KEY_A + (uint8_t)(c - 'a');
    } else if (c >= 'A' && c <= 'Z') {
        *modifier = KEYBOARD_MODIFIER_LEFTSHIFT;
        *key = HID_KEY_A + (uint8_t)(c - 'A');
    } else if (c >= '1' && c <= '9') {
        *key = HID_KEY_1 + (uint8_t)(c - '1');
    } else if (c == '0') {
        *key = HID_KEY_0;
    } else {
        switch (c) {
        case ' ':  *key = HID_KEY_SPACE; break;
        case '\n': *key = HID_KEY_ENTER; break;
        case '\r': *key = HID_KEY_ENTER; break;
        case '\t': *key = HID_KEY_TAB; break;
        case '.':  *key = HID_KEY_PERIOD; break;
        case ',':  *key = HID_KEY_COMMA; break;
        case '/':  *key = HID_KEY_SLASH; break;
        case ';':  *key = HID_KEY_SEMICOLON; break;
        case ':':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_SEMICOLON; break;
        case '-':  *key = HID_KEY_MINUS; break;
        case '_':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_MINUS; break;
        case '=':  *key = HID_KEY_EQUAL; break;
        case '+':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_EQUAL; break;
        case '!':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_1; break;
        case '@':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_2; break;
        case '#':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_3; break;
        case '$':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_4; break;
        case '%':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_5; break;
        case '&':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_7; break;
        case '*':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_8; break;
        case '(':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_9; break;
        case ')':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_0; break;
        case '\'': *key = HID_KEY_APOSTROPHE; break;
        case '"':  *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *key = HID_KEY_APOSTROPHE; break;
        default: break;
        }
    }
}

static uint8_t token_to_modifier(const char *token)
{
    if (strcasecmp(token, "CTRL") == 0)  return KEYBOARD_MODIFIER_LEFTCTRL;
    if (strcasecmp(token, "SHIFT") == 0) return KEYBOARD_MODIFIER_LEFTSHIFT;
    if (strcasecmp(token, "ALT") == 0)   return KEYBOARD_MODIFIER_LEFTALT;
    if (strcasecmp(token, "GUI") == 0 || strcasecmp(token, "WIN") == 0 ||
        strcasecmp(token, "CMD") == 0)   return KEYBOARD_MODIFIER_LEFTGUI;
    return 0;
}

static uint8_t token_to_key(const char *token)
{
    if (strcasecmp(token, "ENTER") == 0 || strcasecmp(token, "RETURN") == 0) return HID_KEY_ENTER;
    if (strcasecmp(token, "TAB") == 0)   return HID_KEY_TAB;
    if (strcasecmp(token, "ESC") == 0 || strcasecmp(token, "ESCAPE") == 0) return HID_KEY_ESCAPE;
    if (strcasecmp(token, "BACKSPACE") == 0) return HID_KEY_BACKSPACE;
    if (strcasecmp(token, "DELETE") == 0) return HID_KEY_DELETE;
    if (strcasecmp(token, "UP") == 0)    return HID_KEY_ARROW_UP;
    if (strcasecmp(token, "DOWN") == 0)  return HID_KEY_ARROW_DOWN;
    if (strcasecmp(token, "LEFT") == 0)  return HID_KEY_ARROW_LEFT;
    if (strcasecmp(token, "RIGHT") == 0) return HID_KEY_ARROW_RIGHT;
    if (strcasecmp(token, "HOME") == 0)  return HID_KEY_HOME;
    if (strcasecmp(token, "END") == 0)   return HID_KEY_END;
    if (strcasecmp(token, "SPACE") == 0) return HID_KEY_SPACE;

    if (strlen(token) == 1) {
        uint8_t mod, key;
        ascii_to_key(token[0], &mod, &key);
        return key;
    }
    return 0;
}

// ---------- event processing ----------

static void process_move(int16_t dx, int16_t dy)
{
    while (dx != 0 || dy != 0) {
        int8_t step_x = (dx > 120) ? 120 : (dx < -120 ? -120 : (int8_t)dx);
        int8_t step_y = (dy > 120) ? 120 : (dy < -120 ? -120 : (int8_t)dy);
        send_mouse(0, step_x, step_y, 0);
        dx -= step_x;
        dy -= step_y;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void process_click(uint8_t button, uint8_t count)
{
    if (count == 0) count = 1;
    for (uint8_t i = 0; i < count; i++) {
        send_mouse(button, 0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(40));
        send_mouse(0, 0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(60));
    }
}

static void process_drag(uint8_t button, int16_t dx, int16_t dy, uint16_t steps)
{
    if (steps == 0) steps = 10;
    send_mouse(button, 0, 0, 0);
    vTaskDelay(pdMS_TO_TICKS(30));

    int16_t acc_x = 0, acc_y = 0;
    for (uint16_t i = 0; i < steps; i++) {
        int16_t target_x = (int16_t)((int32_t)dx * (i + 1) / steps);
        int16_t target_y = (int16_t)((int32_t)dy * (i + 1) / steps);
        int16_t step_x = target_x - acc_x;
        int16_t step_y = target_y - acc_y;
        send_mouse(button, (int8_t)step_x, (int8_t)step_y, 0);
        acc_x = target_x;
        acc_y = target_y;
        vTaskDelay(pdMS_TO_TICKS(15));
    }
    send_mouse(0, 0, 0, 0);
}

static void process_type(const char *text)
{
    size_t len = strlen(text);
    for (size_t i = 0; i < len; i++) {
        uint8_t mod, key;
        ascii_to_key(text[i], &mod, &key);
        if (key != 0) {
            keyboard_press_release(mod, key);
        }
    }
}

static void process_combo(const char *combo)
{
    char buf[HID_TEXT_MAX];
    strncpy(buf, combo, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    uint8_t modifier = 0;
    uint8_t key = 0;
    char *saveptr = NULL;
    char *token = strtok_r(buf, "+", &saveptr);
    while (token != NULL) {
        uint8_t mod = token_to_modifier(token);
        if (mod != 0) {
            modifier |= mod;
        } else {
            key = token_to_key(token);
        }
        token = strtok_r(NULL, "+", &saveptr);
    }
    if (key != 0) {
        keyboard_press_release(modifier, key);
    } else {
        ESP_LOGW(TAG, "unknown key combo: %s", combo);
    }
}

static void hid_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "HID task started, waiting for events");

    for (;;) {
        hid_event_t evt;
        if (xQueueReceive(s_hid_queue, &evt, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        evt.text[HID_TEXT_MAX - 1] = '\0';

        switch (evt.type) {
        case HID_EVT_MOVE:
            process_move(evt.dx, evt.dy);
            break;
        case HID_EVT_CLICK:
            process_click(evt.button ? evt.button : HID_BTN_LEFT, evt.count);
            break;
        case HID_EVT_BUTTON_DOWN:
            send_mouse(evt.button ? evt.button : HID_BTN_LEFT, 0, 0, 0);
            break;
        case HID_EVT_BUTTON_UP:
            send_mouse(0, 0, 0, 0);
            break;
        case HID_EVT_DRAG:
            process_drag(evt.button ? evt.button : HID_BTN_LEFT, evt.dx, evt.dy, evt.steps);
            break;
        case HID_EVT_WHEEL: {
            // Finger-like scrolling: split into small wheel steps, clamp to int8.
            int16_t w = evt.dy;
            int8_t step = (w > 8) ? 8 : (w < -8 ? -8 : (int8_t)w);
            send_mouse(0, 0, 0, step);
            break;
        }
        case HID_EVT_TYPE:
            process_type(evt.text);
            break;
        case HID_EVT_KEY_COMBO:
            process_combo(evt.text);
            break;
        default:
            break;
        }
    }
}

QueueHandle_t hid_get_event_queue(void)
{
    return s_hid_queue;
}

bool hid_enqueue(const hid_event_t *event, TickType_t timeout)
{
    if (s_hid_queue == NULL) return false;
    return xQueueSend(s_hid_queue, event, timeout) == pdTRUE;
}

esp_err_t hid_device_init(void)
{
    if (s_hid_queue != NULL) return ESP_OK;

    s_hid_queue = xQueueCreate(32, sizeof(hid_event_t));
    if (s_hid_queue == NULL) return ESP_ERR_NO_MEM;

    tinyusb_config_t tusb_cfg = TINYUSB_DEFAULT_CONFIG();
    tusb_cfg.descriptor.full_speed_config = hid_configuration_descriptor;

    esp_err_t err = tinyusb_driver_install(&tusb_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tinyusb_driver_install failed: %s", esp_err_to_name(err));
        return err;
    }

    xTaskCreate(hid_task, "hid_task", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "USB HID device initialized (keyboard + mouse)");
    return ESP_OK;
}
