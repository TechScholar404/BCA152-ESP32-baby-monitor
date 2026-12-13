
#include "AppAudio.hpp"
#include "esp_log.h"

extern "C" void app_main(void) {
    ESP_LOGI("BABY_MONITOR",
             "Starting audio acquisition");

    startAudio();
}
