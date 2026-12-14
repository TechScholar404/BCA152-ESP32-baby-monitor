#include "AppModel.hpp"
#include "AppDriver.hpp"

#include <cmath>
#include <cstring>
#include <cstdint>

#include "esp_log.h"
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"

// Verify microphone and model compatibility.
static_assert(
    EI_CLASSIFIER_FREQUENCY == kSampleRate,
    "Sample rate mismatch"
);

static_assert(
    EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE == kModelWindowSamples,
    "Audio frame size mismatch"
);

static_assert(
    EI_CLASSIFIER_SLICE_SIZE == kModelSliceSamples,
    "Model slice size mismatch"
);

static_assert(
    EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW == 4,
    "Model must use four slices per window"
);

namespace {

constexpr const char* TAG = "MODEL";

const int16_t* activeSamples = nullptr;
size_t activeCount = 0;
float activeMean = 0.0f;
unsigned acceptedSlices = 0;

// Edge Impulse audio input callback.
int getAudioData(
    size_t offset,
    size_t length,
    float* out
) {
    if (!activeSamples ||
        !out ||
        offset > activeCount ||
        length > activeCount - offset) {

        return -1;
    }

    for (size_t i = 0; i < length; ++i) {

        // Remove DC offset.
        const float corrected =
            static_cast<float>(
                activeSamples[offset + i]
            ) - activeMean;

        // Preserve signed PCM range.
        out[i] = std::fmax(
            -32768.0f,
            std::fmin(32767.0f, corrected)
        );
    }

    return 0;
}

// Measure microphone signal quality.
void analyzeAudio(
    const int16_t* samples,
    size_t count
) {
    int64_t sum = 0;
    int64_t energy = 0;

    int32_t peak = 0;
    uint32_t clipped = 0;

    for (size_t i = 0; i < count; ++i) {

        const int32_t sample = samples[i];

        sum += sample;

        energy +=
            static_cast<int64_t>(sample) * sample;

        const int32_t magnitude =
            sample < 0 ? -sample : sample;

        if (magnitude > peak) {
            peak = magnitude;
        }

        // Count samples reaching PCM limits.
        if (sample == 32767 || sample == -32768) {
            ++clipped;
        }
    }

    // Calculate DC offset.
    const double mean =
        static_cast<double>(sum) / count;

    activeMean = static_cast<float>(mean);

    // Calculate RMS with DC offset removed.
    const double meanSquare =
        static_cast<double>(energy) / count;

    const double variance =
        std::fmax(0.0, meanSquare - mean * mean);

    const float rms =
        static_cast<float>(std::sqrt(variance));

    ESP_LOGI(
        "AUDIO",
        "RMS=%.2f | Peak=%d | DC=%.2f | Clipped=%u",
        rms,
        static_cast<int>(peak),
        activeMean,
        static_cast<unsigned>(clipped)
    );
}

} // namespace

// Reset continuous inference state.
void resetAudioClassifier() {

    activeSamples = nullptr;
    activeCount = 0;
    activeMean = 0.0f;
    acceptedSlices = 0;

    run_classifier_init();

    ESP_LOGI(
        TAG,
        "Continuous classifier initialized"
    );
}

// Classify a 250 ms audio slice.
ClassificationStatus classifyAudioSlice(
    const int16_t* samples,
    size_t count,
    AudioPrediction& prediction
) {
    prediction = {};

    // Validate incoming audio.
    if (!samples ||
        count != EI_CLASSIFIER_SLICE_SIZE) {

        ESP_LOGE(TAG, "Invalid audio slice");

        return ClassificationStatus::Failed;
    }

    activeSamples = samples;
    activeCount = count;

    // Calculate RMS, peak, DC and clipping.
    analyzeAudio(samples, count);

    // Configure Edge Impulse signal.
    signal_t signal = {};

    signal.total_length = count;
    signal.get_data = getAudioData;

    ei_impulse_result_t result = {};

    // Perform continuous inference.
    const EI_IMPULSE_ERROR status =
        run_classifier_continuous(
            &signal,
            &result,
            false,
            false
        );

    // Release active audio references.
    activeSamples = nullptr;
    activeCount = 0;
    activeMean = 0.0f;

    // Check inference result.
    if (status != EI_IMPULSE_OK) {

        ESP_LOGE(
            TAG,
            "Continuous inference failed: %d",
            static_cast<int>(status)
        );

        return ClassificationStatus::Failed;
    }

    // Collect four slices for the model window.
    if (acceptedSlices <
        EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW) {

        ++acceptedSlices;
    }

    // Wait until the model is ready.
    if (acceptedSlices <
            EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW ||
        result.timing.classification == 0) {

        ESP_LOGI(
            TAG,
            "Collecting model window: %u/%u slices",
            acceptedSlices,
            static_cast<unsigned>(
                EI_CLASSIFIER_SLICES_PER_MODEL_WINDOW
            )
        );

        return ClassificationStatus::WarmingUp;
    }

    bool foundCrying = false;
    bool foundNoise = false;

    // Extract model classification results.
    for (size_t i = 0;
         i < EI_CLASSIFIER_LABEL_COUNT;
         ++i) {

        const char* label =
            ei_classifier_inferencing_categories[i];

        const float score =
            result.classification[i].value;

        // Validate confidence values.
        if (!std::isfinite(score) ||
            score < 0.0f ||
            score > 1.0f) {

            ESP_LOGE(
                TAG,
                "Invalid confidence score"
            );

            return ClassificationStatus::Failed;
        }

        if (std::strcmp(label, "crying") == 0) {

            prediction.crying = score;
            foundCrying = true;

        } else if (
            std::strcmp(label, "noise") == 0
        ) {

            prediction.noise = score;
            foundNoise = true;
        }
    }

    // Ensure both model labels are available.
    if (!foundCrying ||
        !foundNoise ||
        prediction.crying + prediction.noise <= 0.0f) {

        ESP_LOGE(
            TAG,
            "Required model outputs unavailable"
        );

        return ClassificationStatus::Failed;
    }

    // Store actual processing times.
    prediction.dsp_ms = result.timing.dsp;

    prediction.inference_ms =
        result.timing.classification;

    return ClassificationStatus::Ready;
}