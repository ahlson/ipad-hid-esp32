#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "sdkconfig.h"
#include "hid_device.h"
#include "tcp_server.h"

static const char *TAG = "tcp_server";

#define TCP_RX_BUF 512
#define TCP_LINE_BUF 512

static uint8_t parse_button(const char *s)
{
    if (s == NULL) return HID_BTN_LEFT;
    if (strcasecmp(s, "left") == 0)   return HID_BTN_LEFT;
    if (strcasecmp(s, "right") == 0)  return HID_BTN_RIGHT;
    if (strcasecmp(s, "middle") == 0) return HID_BTN_MIDDLE;
    return HID_BTN_LEFT;
}

static void send_all(int sock, const char *text)
{
    size_t len = strlen(text);
    size_t sent = 0;
    while (sent < len) {
        int n = send(sock, text + sent, len - sent, 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

static void handle_line(int sock, char *line)
{
    // Strip CR/LF and leading spaces.
    while (*line == ' ' || *line == '\t') line++;
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) {
        line[--len] = '\0';
    }
    if (len == 0) return;

    char cmd[32] = {0};
    char arg1[128] = {0};
    char arg2[64] = {0};
    char arg3[64] = {0};
    char arg4[64] = {0};
    int n = sscanf(line, "%31s %127s %63s %63s %63s", cmd, arg1, arg2, arg3, arg4);

    hid_event_t evt = {0};
    const char *reply = "ERR unknown command\n";
    bool need_enqueue = false;

    if (strcasecmp(cmd, "PING") == 0) {
        send_all(sock, "PONG\n");
        return;
    }
    if (strcasecmp(cmd, "STATUS") == 0) {
        send_all(sock, "OK HID device ready\n");
        return;
    }
    if (strcasecmp(cmd, "MOVE") == 0 && n >= 3) {
        evt.type = HID_EVT_MOVE;
        evt.dx = (int16_t)atoi(arg1);
        evt.dy = (int16_t)atoi(arg2);
        need_enqueue = true;
    } else if (strcasecmp(cmd, "CLICK") == 0) {
        evt.type = HID_EVT_CLICK;
        evt.button = (n >= 2) ? parse_button(arg1) : HID_BTN_LEFT;
        evt.count = (n >= 3) ? (uint8_t)atoi(arg2) : 1;
        if (evt.count == 0) evt.count = 1;
        need_enqueue = true;
    } else if (strcasecmp(cmd, "DOWN") == 0) {
        evt.type = HID_EVT_BUTTON_DOWN;
        evt.button = (n >= 2) ? parse_button(arg1) : HID_BTN_LEFT;
        need_enqueue = true;
    } else if (strcasecmp(cmd, "UP") == 0) {
        evt.type = HID_EVT_BUTTON_UP;
        need_enqueue = true;
    } else if (strcasecmp(cmd, "DRAG") == 0 && n >= 3) {
        evt.type = HID_EVT_DRAG;
        evt.dx = (int16_t)atoi(arg1);
        evt.dy = (int16_t)atoi(arg2);
        evt.steps = (n >= 4) ? (uint16_t)atoi(arg3) : 10;
        evt.button = (n >= 5) ? parse_button(arg4) : HID_BTN_LEFT;
        need_enqueue = true;
    } else if (strcasecmp(cmd, "WHEEL") == 0 && n >= 2) {
        evt.type = HID_EVT_WHEEL;
        evt.dy = (int16_t)atoi(arg1);   // vertical scroll amount; +down / -up
        need_enqueue = true;
    } else if (strcasecmp(cmd, "TYPE") == 0 && n >= 2) {
        evt.type = HID_EVT_TYPE;
        // Preserve spaces in the payload: locate "TYPE " and copy the rest.
        const char *p = strchr(line, ' ');
        if (p != NULL) {
            p++;
            strncpy(evt.text, p, HID_TEXT_MAX - 1);
        } else {
            strncpy(evt.text, arg1, HID_TEXT_MAX - 1);
        }
        evt.text[HID_TEXT_MAX - 1] = '\0';
        need_enqueue = true;
    } else if (strcasecmp(cmd, "KEY") == 0 && n >= 2) {
        evt.type = HID_EVT_KEY_COMBO;
        const char *p = strchr(line, ' ');
        if (p != NULL) p++;
        strncpy(evt.text, p ? p : arg1, HID_TEXT_MAX - 1);
        evt.text[HID_TEXT_MAX - 1] = '\0';
        need_enqueue = true;
    }

    if (need_enqueue) {
        bool ok = hid_enqueue(&evt, pdMS_TO_TICKS(1000));
        reply = ok ? "OK\n" : "ERR busy\n";
    }
    send_all(sock, reply);
}

static void tcp_client_task(void *arg)
{
    int sock = (int)(intptr_t)arg;
    char buf[TCP_RX_BUF];
    char line[TCP_LINE_BUF];
    size_t line_len = 0;

    for (;;) {
        int n = recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) break;

        for (int i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                line[line_len] = '\0';
                handle_line(sock, line);
                line_len = 0;
            } else if (line_len < sizeof(line) - 1) {
                line[line_len++] = c;
            }
        }
    }
    close(sock);
    vTaskDelete(NULL);
}

static void tcp_server_task(void *arg)
{
    (void)arg;
    int listen_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "socket failed: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }

    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(CONFIG_IPAD_TCP_PORT);

    if (bind(listen_sock, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        ESP_LOGE(TAG, "bind failed: errno %d", errno);
        close(listen_sock);
        vTaskDelete(NULL);
        return;
    }
    if (listen(listen_sock, 2) != 0) {
        ESP_LOGE(TAG, "listen failed: errno %d", errno);
        close(listen_sock);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "TCP server listening on port %d", CONFIG_IPAD_TCP_PORT);

    for (;;) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_sock = accept(listen_sock, (struct sockaddr *)&client_addr, &client_len);
        if (client_sock < 0) {
            ESP_LOGW(TAG, "accept failed: errno %d", errno);
            continue;
        }
        ESP_LOGI(TAG, "client connected: %s", inet_ntoa(client_addr.sin_addr));
        xTaskCreate(tcp_client_task, "tcp_client", 4096,
                    (void *)(intptr_t)client_sock, 4, NULL);
    }
}

esp_err_t tcp_server_init(void)
{
    xTaskCreate(tcp_server_task, "tcp_server", 4096, NULL, 4, NULL);
    return ESP_OK;
}
