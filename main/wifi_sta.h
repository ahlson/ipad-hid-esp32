#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

esp_err_t wifi_sta_init(void);
bool wifi_sta_wait_connected(TickType_t timeout_ms);
bool wifi_sta_get_ip(char *buf, size_t len);
