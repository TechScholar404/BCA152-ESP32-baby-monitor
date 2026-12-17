#include "CryConfirmation.hpp"
#include "AppAudio.hpp"
#include "AppDriver.hpp"
#include "AppModel.hpp"
#include "AppUploader.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace {

constexpr size_t kSliceSamples = kModelSliceSamples;
constexpr unsigned kPcmQueueDepth = 16;
constexpr unsigned kHeapLogIntervalMs = 30000;

// Detection settings


constexpr unsigned kRainMakerHoldMs = 30000;

constexpr bool kAudioDiagnostics = false;

static_assert(
    kSampleRate == 16000,
    "Model requires 16 kHz audio"
);

static_assert(
    kSliceSamples * 4 == kModelWindowSamples,
    "Expected four continuous-inference slices"
);

struct AudioSlice {
    uint32_t sequence;
};

struct AudioChunk {
    uint32_t sequence;
    int16_t pcm[kChunkSamples];
};

QueueHandle_t pcmQueue = nullptr;

CryEventCallback eventCallback = nullptr;

int16_t slice[kSliceSamples];

QueueHandle_t readySlices = nullptr;
QueueHandle_t sliceDone = nullptr;

// Monitor internal memory
void logHeap(const char* stage) {

    constexpr uint32_t caps =
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

    ESP_LOGI(
        "MEM",
        "%s: Free heap=%u bytes | Largest block=%u bytes",
        stage,
        static_cast<unsigned>(
            heap_caps_get_free_size(caps)
        ),
        static_cast<unsigned>(
            heap_caps_get_largest_free_block(caps)
        )
    );
}


// Require three consecutive predictions


const char* stateText(CryState state) {

    switch (state) {

        case CryState::Crying:
            return "CRYING DETECTED";

        case CryState::NoCrying:
            return "NO CRYING";

        default:
            return "ANALYZING";
    }
}

// Audio quality diagnostics
void logAudioQuality(const int16_t* pcm) {

    if (!kAudioDiagnostics) {
        return;
    }

    double sum = 0.0;
    double sumSquares = 0.0;

    int peak = 0;
    unsigned clipped = 0;

    for (size_t i = 0; i < kSliceSamples; ++i) {

        const int32_t value = pcm[i];

        const int magnitude =
            value < 0 ? -value : value;

        if (magnitude > peak) {
            peak = magnitude;
        }

        if (value == 32767 || value == -32768) {
            ++clipped;
        }

        sum += value;

        sumSquares +=
            static_cast<double>(value) * value;
    }

    ESP_LOGI(
        "AUDIO",
        "Peak=%d RMS=%.2f DC=%.2f Clipped=%u",
        peak,
        std::sqrt(sumSquares / kSliceSamples),
        sum / kSliceSamples,
        clipped
    );
}

// Acquire microphone samples
void FeedTask(void*) {

    AudioChunk chunk{};

    uint32_t sequence = 0;

    bool warned = false;

    ESP_LOGI("FEED", "FeedTask started");

    while (true) {

        chunk.sequence = sequence++;

        if (!micRead(chunk.pcm)) {

            AppUploader::instance().audioGap();

            ESP_LOGW(
                "FEED",
                "Microphone read failed"
            );

            vTaskDelay(pdMS_TO_TICKS(10));

            continue;
        }

        // Send the same microphone samples
        // to the Edge Impulse uploader.

        AppUploader::instance().feed(
            chunk.pcm,
            kChunkSamples
        );

        // Continue normal local AI detection.

        if (
            xQueueSend(
                pcmQueue,
                &chunk,
                0
            ) != pdPASS
        ) {

            if (!warned) {

                ESP_LOGW(
                    "FEED",
                    "PCM queue full; dropping chunk"
                );

                warned = true;
            }

        } else {

            warned = false;
        }
    }
}

// Assemble continuous inference slices
void DetectTask(void*) {

    AudioChunk chunk{};

    size_t used = 0;

    uint32_t sliceSequence = 0;
    uint32_t previousChunk = 0;

    bool havePrevious = false;

    ESP_LOGI("DETECT", "DetectTask started");

    while (true) {

        if (
            xQueueReceive(
                pcmQueue,
                &chunk,
                portMAX_DELAY
            ) != pdTRUE
        ) {
            continue;
        }

        if (
            havePrevious &&
            chunk.sequence != previousChunk + 1u
        ) {

            used = 0;

            ++sliceSequence;

            ESP_LOGW(
                "DETECT",
                "PCM gap; restarting audio slice"
            );
        }

        previousChunk = chunk.sequence;

        havePrevious = true;

        for (size_t i = 0; i < kChunkSamples; ++i) {

            slice[used++] = chunk.pcm[i];

            if (used != kSliceSamples) {
                continue;
            }

            const AudioSlice ready{
                sliceSequence++
            };

            ESP_ERROR_CHECK(
                xQueueSend(
                    readySlices,
                    &ready,
                    portMAX_DELAY
                ) == pdPASS
                    ? ESP_OK
                    : ESP_FAIL
            );

            uint8_t done = 0;

            ESP_ERROR_CHECK(
                xQueueReceive(
                    sliceDone,
                    &done,
                    portMAX_DELAY
                ) == pdTRUE
                    ? ESP_OK
                    : ESP_FAIL
            );

            used = 0;
        }
    }
}

// RainMaker 30-second hold
struct ReportGate {

    bool on = false;

    TickType_t lastCry = 0;

    void observe(
        bool confirmedCry,
        TickType_t now
    ) {

        if (!confirmedCry) {
            return;
        }

        lastCry = now;

        if (!on) {

            on = true;

            ESP_LOGI(
                "ACTION",
                "RainMaker request: ON"
            );

            if (eventCallback) {
                eventCallback(true);
            }
        }
    }

    void expire(TickType_t now) {

        if (!on) {
            return;
        }

        if (
            now - lastCry >=
            pdMS_TO_TICKS(kRainMakerHoldMs)
        ) {

            on = false;

            ESP_LOGI(
                "ACTION",
                "30-second hold expired"
            );

            ESP_LOGI(
                "ACTION",
                "RainMaker request: OFF"
            );

            if (eventCallback) {
                eventCallback(false);
            }
        }
    }
};

// Reject constant or extremely sparse audio
bool usableAudio(
    const int16_t* data,
    size_t n
) {

    size_t changes = 0;

    for (size_t i = 1; i < n; ++i) {

        if (data[i] != data[i - 1]) {
            ++changes;
        }
    }

    return n > 1 &&
           changes >= (n + 99) / 100;
}

// Release the shared inference slice
void releaseSlice() {

    const uint8_t done = 1;

    ESP_ERROR_CHECK(
        xQueueSend(
            sliceDone,
            &done,
            portMAX_DELAY
        ) == pdPASS
            ? ESP_OK
            : ESP_FAIL
    );
}

// Run Edge Impulse classification
void ActionTask(void*) {

    CryConfirmation confirmation;

    ReportGate report;

    uint32_t previousSequence = 0;

    bool havePrevious = false;

    TickType_t lastHeapLog = 0;

    bool firstHeapLog = true;

    bool needInit = true;
    bool badAudio = false;

    TickType_t warnedAt = 0;
    TickType_t failedAt = 0;

    bool coolingDown = false;

    ESP_LOGI(
        "ACTION",
        "ActionTask started"
    );

    ESP_LOGI(
        "ACTION",
        "Cry confirmation: >= %.0f%% for %u consecutive predictions",
        kCryThreshold * 100.0f,
        kRequiredCryFrames
    );

    ESP_LOGI(
        "ACTION",
        "RainMaker hold: 30 seconds"
    );

    while (true) {

        // Check the hold timer even when
        // no new classification is available.

        report.expire(xTaskGetTickCount());

        AudioSlice frame{};

        if (
            xQueueReceive(
                readySlices,
                &frame,
                pdMS_TO_TICKS(100)
            ) != pdTRUE
        ) {
            continue;
        }

        if (
            havePrevious &&
            frame.sequence != previousSequence + 1u
        ) {

            confirmation.reset();

            needInit = true;

            ESP_LOGW(
                "ACTION",
                "Audio discontinuity; model and confirmation reset"
            );
        }

        previousSequence = frame.sequence;

        havePrevious = true;

        const TickType_t now =
            xTaskGetTickCount();

        if (
            firstHeapLog ||
            now - lastHeapLog >=
            pdMS_TO_TICKS(kHeapLogIntervalMs)
        ) {

            logHeap("Before inference");

            lastHeapLog = now;

            firstHeapLog = false;
        }

        if (!usableAudio(slice, kSliceSamples)) {

            releaseSlice();

            confirmation.reset();

            needInit = true;

            if (
                !badAudio ||
                now - warnedAt >=
                pdMS_TO_TICKS(5000)
            ) {

                ESP_LOGW(
                    "MIC",
                    "Input constant or sparse; status UNKNOWN; check SD, clocks and L/R"
                );

                warnedAt = now;
            }

            badAudio = true;

            continue;
        }

        if (badAudio) {

            ESP_LOGI(
                "MIC",
                "Input varying again; collecting a fresh window"
            );

            badAudio = false;
        }

        if (
            coolingDown &&
            now - failedAt <
            pdMS_TO_TICKS(5000)
        ) {

            releaseSlice();

            continue;
        }

        coolingDown = false;

        if (needInit) {

            resetAudioClassifier();

            needInit = false;
        }

        logAudioQuality(slice);

        AudioPrediction result{};

        const ClassificationStatus status =
            classifyAudioSlice(
                slice,
                kSliceSamples,
                result
            );

        releaseSlice();

        if (
            status ==
            ClassificationStatus::WarmingUp
        ) {
            continue;
        }

        if (
            status != ClassificationStatus::Ready ||
            !std::isfinite(result.crying) ||
            !std::isfinite(result.noise)
        ) {

            confirmation.reset();

            needInit = true;

            failedAt = xTaskGetTickCount();

            coolingDown = true;

            logHeap("Inference failure");

            ESP_LOGE(
                "ACTION",
                "Classification failed; status unknown; retry in 5 s"
            );

            continue;
        }

        const CryState state =
            confirmation.update(
                result.crying,
                result.noise
            );

        ESP_LOGI(
            "ACTION",
            "Crying: %.2f%% | Noise: %.2f%% | Confirmation: %u/%u | Status: %s",
            result.crying * 100.0f,
            result.noise * 100.0f,
            confirmation.cryCount,
            kRequiredCryFrames,
            stateText(state)
        );

        // Refresh the RainMaker hold only
        // after a confirmed crying prediction.

        report.observe(
            state == CryState::Crying &&
            confirmation.cryCount >=
                kRequiredCryFrames,
            xTaskGetTickCount()
        );

        if (kAudioDiagnostics) {

            ESP_LOGI(
                "ACTION",
                "DSP: %lu ms | Inference: %lu ms",
                static_cast<unsigned long>(
                    result.dsp_ms
                ),
                static_cast<unsigned long>(
                    result.inference_ms
                )
            );
        }
    }
}

} // namespace

// Initialize the audio subsystem
void startAudio(CryEventCallback callback) {

    eventCallback = callback;

    logHeap("Before audio initialization");

    pcmQueue = xQueueCreate(
        kPcmQueueDepth,
        sizeof(AudioChunk)
    );

    readySlices = xQueueCreate(
        1,
        sizeof(AudioSlice)
    );

    sliceDone = xQueueCreate(
        1,
        sizeof(uint8_t)
    );

    ESP_ERROR_CHECK(
        pcmQueue &&
        readySlices &&
        sliceDone
            ? ESP_OK
            : ESP_ERR_NO_MEM
    );

    micInit();

    ESP_LOGI(
        "DRIVER",
        "I2S microphone initialized"
    );

    ESP_LOGI(
        "AUDIO",
        "Sample rate: %u Hz",
        static_cast<unsigned>(kSampleRate)
    );

    ESP_LOGI(
        "AUDIO",
        "Model window: %u samples",
        static_cast<unsigned>(
            kModelWindowSamples
        )
    );

    ESP_LOGI(
        "AUDIO",
        "Target detection interval: %u ms",
        static_cast<unsigned>(
            kSliceSamples * 1000 /
            kSampleRate
        )
    );

    ESP_ERROR_CHECK(
        xTaskCreate(
            ActionTask,
            "ActionTask",
            16384,
            nullptr,
            3,
            nullptr
        ) == pdPASS
            ? ESP_OK
            : ESP_FAIL
    );

    ESP_ERROR_CHECK(
        xTaskCreate(
            DetectTask,
            "DetectTask",
            4096,
            nullptr,
            4,
            nullptr
        ) == pdPASS
            ? ESP_OK
            : ESP_FAIL
    );

    ESP_ERROR_CHECK(
        xTaskCreate(
            FeedTask,
            "FeedTask",
            4096,
            nullptr,
            5,
            nullptr
        ) == pdPASS
            ? ESP_OK
            : ESP_FAIL
    );

    ESP_LOGI(
        "AUDIO",
        "Continuous inference: %u-byte PCM slice, %u queued chunks",
        static_cast<unsigned>(sizeof(slice)),
        kPcmQueueDepth
    );

    logHeap("After audio initialization");

    ESP_LOGI(
        "BABY_MONITOR",
        "Audio system ready"
    );
}
