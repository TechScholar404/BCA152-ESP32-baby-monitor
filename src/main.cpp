#include "AppAudio.hpp"
#include "AppModel.hpp"
#include "esp_log.h"

extern "C" void app_main(void) {

    ESP_LOGI("BABY_MONITOR",
             "Starting Baby Monitor System");

    // Start microphone acquisition and feed task.
    ESP_LOGI("BABY_MONITOR",
             "Starting audio acquisition");

    startAudio();

    // Start Edge Impulse model verification.
    ESP_LOGI("BABY_MONITOR",
             "Starting model inference test");

    startModelProbe();
}