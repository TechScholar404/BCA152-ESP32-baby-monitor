#include "AppAudio.hpp"
#include "esp_log.h"

namespace {

void onCryChanged(bool crying) {
    if (crying) {
        ESP_LOGW("ACTION", "EVENT: BABY CRYING STARTED");
    } else {
        ESP_LOGI("ACTION", "EVENT: BABY CRYING STOPPED");
    }
}

} // namespace

extern "C" void app_main(void) {
    ESP_LOGI("BABY_MONITOR", "Starting Baby Monitor System");
    startAudio(onCryChanged);
}
