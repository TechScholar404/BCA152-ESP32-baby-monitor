#include "AppAudio.hpp"
#include "AppRmaker.hpp"

#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

namespace {

AppRmaker app_rmaker;

void initNetwork() {

    ESP_ERROR_CHECK(nvs_flash_init());

    ESP_ERROR_CHECK(esp_netif_init());

    ESP_ERROR_CHECK(
        esp_event_loop_create_default()
    );

    esp_netif_t* station =
        esp_netif_create_default_wifi_sta();

    ESP_ERROR_CHECK(
        station ? ESP_OK : ESP_FAIL
    );

    wifi_init_config_t config =
        WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(
        esp_wifi_init(&config)
    );

    ESP_ERROR_CHECK(
        esp_wifi_set_mode(WIFI_MODE_STA)
    );
}

void onCryChanged(bool crying) {

    if (crying) {
        ESP_LOGW(
            "ACTION",
            "EVENT: BABY CRYING STARTED"
        );
    } else {
        ESP_LOGI(
            "ACTION",
            "EVENT: BABY CRYING STOPPED"
        );
    }
}

} // namespace

extern "C" void app_main(void) {

    ESP_LOGI(
        "BABY_MONITOR",
        "Starting Baby Monitor System"
    );

    // Initialize network resources.
    initNetwork();

    // Initialize RainMaker.
    ESP_ERROR_CHECK(
        app_rmaker.init()
    );

    // Start microphone, detection and action tasks.
    startAudio(onCryChanged);

    ESP_LOGI(
        "BABY_MONITOR",
        "Baby Monitor System Ready"
    );
}