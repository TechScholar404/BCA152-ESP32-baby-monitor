#include "AppModel.hpp"

#include <algorithm>
#include <cmath>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "edge-impulse-sdk/classifier/ei_run_classifier.h"

static const char* TAG = "MODEL";

static int getSignalData(
    size_t offset,
    size_t length,
    float* out_ptr
) {
    const size_t total =
        EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE;

    if (offset > total || length > total - offset) {
        return -1;
    }

    // Generate synthetic silence for the initial test.
    std::fill_n(out_ptr, length, 0.0f);

    return 0;
}

static void modelProbeTask(void* parameter) {

    ESP_LOGI(TAG, "Edge Impulse model test started");

    ESP_LOGI(TAG, "Frequency: %d Hz",
             (int) EI_CLASSIFIER_FREQUENCY);

    ESP_LOGI(TAG, "Input frame: %d samples",
             (int) EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE);

    ESP_LOGI(TAG, "Number of labels: %d",
             (int) EI_CLASSIFIER_LABEL_COUNT);

    signal_t signal = {};

    signal.total_length =
        EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE;

    signal.get_data = getSignalData;

    ei_impulse_result_t result = {};

    EI_IMPULSE_ERROR status =
        run_classifier(&signal, &result, false);

    if (status != EI_IMPULSE_OK) {

        ESP_LOGE(TAG, "Inference failed: %d",
                 (int) status);

        vTaskDelete(nullptr);
        return;
    }

    ESP_LOGI(TAG, "Classification results:");

    bool valid = true;

    for (size_t i = 0;
         i < EI_CLASSIFIER_LABEL_COUNT;
         i++) {

        float score = result.classification[i].value;

        ESP_LOGI(TAG, "%s: %.5f",
                 ei_classifier_inferencing_categories[i],
                 score);

        if (!std::isfinite(score) ||
            score < 0.0f || score > 1.0f) {
            valid = false;
        }
    }

    ESP_LOGI(TAG, "DSP time: %d ms",
             (int) result.timing.dsp);

    ESP_LOGI(TAG, "Inference time: %d ms",
             (int) result.timing.classification);

    if (valid) {
        ESP_LOGI(TAG, "MODEL TEST PASSED");
    } else {
        ESP_LOGE(TAG, "MODEL TEST FAILED: Invalid scores");
    }

    vTaskDelete(nullptr);
}

bool startModelProbe() {

    BaseType_t result = xTaskCreate(
        modelProbeTask,
        "modelProbe",
        16384,
        nullptr,
        3,
        nullptr
    );

    if (result != pdPASS) {
        ESP_LOGE(TAG, "Unable to create model test task");
        return false;
    }

    return true;
}