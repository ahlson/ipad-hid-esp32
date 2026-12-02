#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hid_device.h"
#include "tcp_server.h"
#include "wifi_sta.h"

static const char *TAG = "app_main";

void app_main(void)
{
    ESP_LOGI(TAG, "iPad HID controller starting");

    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err != ESP_OK) {
        // Do NOT erase flash: user safety rule forbids destructive operations.
        ESP_LOGE(TAG, "nvs_flash_init failed: %s (Wi-Fi may not work)",
                 esp_err_to_name(nvs_err));
    }

    esp_err_t hid_err = hid_device_init();
    if (hid_err != ESP_OK) {
        ESP_LOGE(TAG, "HID init failed: %s", esp_err_to_name(hid_err));
    }

    if (nvs_err == ESP_OK) {
        wifi_sta_init();
        if (wifi_sta_wait_connected(pdMS_TO_TICKS(30000))) {
            char ip[16] = {0};
            if (wifi_sta_get_ip(ip, sizeof(ip))) {
                ESP_LOGI(TAG, "Control endpoint: %s:%d", ip, CONFIG_IPAD_TCP_PORT);
            }
        } else {
            ESP_LOGE(TAG, "Wi-Fi connection failed; TCP server still started");
        }
    }

    tcp_server_init();
    ESP_LOGI(TAG, "Initialization done");
}
