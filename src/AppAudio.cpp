
#include "AppAudio.hpp"
#include "AppDriver.hpp"
#include "esp_log.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static void FeedTask(void *) {
    int16_t pcm[kChunkSamples];
    uint32_t count = 0;
    int peak = 0;

    while (true) {
        if (!micRead(pcm)) {
            ESP_LOGW("FEED", "Read failed");

            count = 0;
            peak = 0;

            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        for (int32_t s : pcm) {
            int v = s < 0 ? -s : s;

            if (v > peak) {
                peak = v;
            }

            if (++count == kSampleRate) {
                ESP_LOGI("FEED",
                         "Samples=%u Peak=%d",
                         (unsigned)count, peak);

                count = 0;
                peak = 0;
            }
        }
    }
}

void startAudio() {
    micInit();

    ESP_ERROR_CHECK(
        xTaskCreate(
            FeedTask,
            "FeedTask",
            4096,
            nullptr,
            5,
            nullptr
        ) == pdPASS ? ESP_OK : ESP_FAIL
    );
}
