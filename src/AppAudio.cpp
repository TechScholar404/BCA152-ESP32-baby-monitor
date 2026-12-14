#include "AppAudio.hpp"
#include "AppDriver.hpp"
#include "AppModel.hpp"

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
constexpr unsigned kPcmQueueDepth = 32; // 256 ms at 128 samples/chunk
constexpr unsigned kHeapLogIntervalMs = 5000;

constexpr float kCryThreshold = 0.80f;
constexpr float kNoiseThreshold = 0.65f;
constexpr unsigned kRequiredCryVotes = 3;
constexpr unsigned kRequiredNoiseFrames = 2;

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

// One immutable slice is shared by DetectTask and ActionTask.
// The producer continues to collect chunks while the consumer owns the slice.
int16_t slice[kSliceSamples];
QueueHandle_t readySlices = nullptr;
QueueHandle_t sliceDone = nullptr;

void logHeap(const char* stage) {
    constexpr uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    ESP_LOGI("MEM", "%s: Free heap=%u bytes | Largest block=%u bytes",
             stage,
             static_cast<unsigned>(heap_caps_get_free_size(caps)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(caps)));
}

enum class CryState {
    Uncertain,
    NoCrying,
    Crying
};

struct CryConfirmation {

    uint8_t history = 0;
    unsigned noiseCount = 0;
    CryState state = CryState::Uncertain;

    void reset() {
        history = 0;
        noiseCount = 0;
        state = CryState::Uncertain;
    }

    CryState update(float crying, float noise) {

        const bool cry =
            crying >= kCryThreshold &&
            crying > noise;

        const bool quiet =
            noise >= kNoiseThreshold &&
            noise > crying;

        history = static_cast<uint8_t>(
            ((history << 1) | (cry ? 1u : 0u))
            & 0x0fu
        );

        unsigned votes = 0;

        for (unsigned i = 0; i < 4; ++i) {
            votes += (history >> i) & 1u;
        }

        if (quiet) {
            if (noiseCount < kRequiredNoiseFrames) {
                ++noiseCount;
            }
        } else {
            noiseCount = 0;
        }

        if (noiseCount >= kRequiredNoiseFrames) {

            state = CryState::NoCrying;
            history = 0;

        } else if (cry && votes >= kRequiredCryVotes) {

            state = CryState::Crying;

        } else if (state != CryState::Crying) {

            if (cry || !quiet) {
                state = CryState::Uncertain;
            }
        }

        return state;
    }
};

const char *stateText(CryState state) {

    switch (state) {

        case CryState::Crying:
            return "CRYING DETECTED";

        case CryState::NoCrying:
            return "NO CRYING";

        default:
            return "ANALYZING";
    }
}

void logAudioQuality(const int16_t *pcm) {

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

// FeedTask acquires PCM chunks from the I2S microphone.
// The queue transfers a copy of each chunk to DetectTask.
void FeedTask(void *) {
    AudioChunk chunk{};
    uint32_t sequence = 0;
    bool warned = false;
    ESP_LOGI("FEED", "FeedTask started");

    while (true) {
        chunk.sequence = sequence++;
        if (!micRead(chunk.pcm)) {
            ESP_LOGW("FEED", "Microphone read failed");
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (xQueueSend(pcmQueue, &chunk, 0) != pdPASS) {
            if (!warned) {
                ESP_LOGW("FEED", "PCM queue full; dropping chunk");
                warned = true;
            }
        } else {
            warned = false;
        }
    }
}

// DetectTask owns the PCM slice except while ActionTask is classifying.
// FeedTask collects new chunks into pcmQueue during that time. If inference
// or cloud processing falls behind, a sequence gap invalidates the stream.
void DetectTask(void *) {
    AudioChunk chunk{};
    size_t used = 0;
    uint32_t sliceSequence = 0;
    uint32_t previousChunk = 0;
    bool havePrevious = false;

    ESP_LOGI("DETECT", "DetectTask started");

    while (true) {
        if (xQueueReceive(pcmQueue, &chunk, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        if (havePrevious && chunk.sequence != previousChunk + 1u) {
            used = 0;
            ++sliceSequence;
            ESP_LOGW("DETECT", "PCM gap; restarting audio slice");
        }

        previousChunk = chunk.sequence;
        havePrevious = true;

        for (size_t i = 0; i < kChunkSamples; ++i) {
            slice[used++] = chunk.pcm[i];

            if (used != kSliceSamples) {
                continue;
            }

            const AudioSlice ready{sliceSequence++};
            ESP_ERROR_CHECK(
                xQueueSend(readySlices, &ready, portMAX_DELAY) == pdPASS
                    ? ESP_OK : ESP_FAIL
            );

            // Do not overwrite or reuse a slice while the model
            // reads it. The bounded PCM queue absorbs new microphone data.
            uint8_t done = 0;
            ESP_ERROR_CHECK(
                xQueueReceive(sliceDone, &done, portMAX_DELAY) == pdTRUE
                    ? ESP_OK : ESP_FAIL
            );
            used = 0; // The SDK keeps the rolling feature window, not raw PCM.
        }
    }
}

// Events are emitted only when the confirmed state changes.
// Diagnostic hold for the reported state only. Never sleep the audio task.
struct ReportGate {
    bool on = false;
    TickType_t started = 0;
    bool change(CryState state, TickType_t now) {
        if (state == CryState::Uncertain) return false;
        if (state == CryState::Crying) {
            if (on) return false;
            on = true;
            started = now;
            return true;
        }
        if (!on || static_cast<TickType_t>(now - started) < pdMS_TO_TICKS(10000))
            return false;
        on = false;
        return true;
    }
};

void ActionTask(void *) {

    CryConfirmation confirmation;
    ReportGate report;

    uint32_t previousSequence = 0;
    bool havePrevious = false;
    TickType_t lastHeapLog = 0;
    bool firstHeapLog = true;

    ESP_LOGI("ACTION", "ActionTask started");
    resetAudioClassifier();

    while (true) {

        AudioSlice frame{};

        if (xQueueReceive(
                readySlices,
                &frame,
                portMAX_DELAY
            ) != pdTRUE) {

            continue;
        }

        if (havePrevious &&
            frame.sequence != previousSequence + 1u) {

            confirmation.reset();
            resetAudioClassifier();

            ESP_LOGW(
                "ACTION",
                "Audio discontinuity; model and confirmation reset"
            );
        }

        previousSequence = frame.sequence;
        havePrevious = true;

        const TickType_t now = xTaskGetTickCount();
        if (firstHeapLog ||
            now - lastHeapLog >= pdMS_TO_TICKS(kHeapLogIntervalMs)) {
            logHeap("Before inference");
            lastHeapLog = now;
            firstHeapLog = false;
        }

        logAudioQuality(slice);

        AudioPrediction result{};

        const ClassificationStatus status = classifyAudioSlice(
            slice,
            kSliceSamples,
            result
        );

        // Release the shared slice before reporting cloud events.
        const uint8_t done = 1;
        ESP_ERROR_CHECK(
            xQueueSend(sliceDone, &done, portMAX_DELAY) == pdPASS
                ? ESP_OK : ESP_FAIL
        );

        if (status == ClassificationStatus::WarmingUp) {
            continue;
        }

        if (status != ClassificationStatus::Ready ||
            !std::isfinite(result.crying) ||
            !std::isfinite(result.noise)) {

            confirmation.reset();
            resetAudioClassifier();
            logHeap("Inference failure");

            ESP_LOGE(
                "ACTION",
                "Classification failed; status unknown"
            );

            continue;
        }

        const CryState state = confirmation.update(
            result.crying,
            result.noise
        );

        ESP_LOGI(
            "ACTION",
            "Crying: %.2f%% | Noise: %.2f%% | Status: %s",
            result.crying * 100.0f,
            result.noise * 100.0f,
            stateText(state)
        );

        if (eventCallback && report.change(state, xTaskGetTickCount())) {
            ESP_LOGI("ACTION", "RainMaker request: %s (10 s minimum ON)",
                     report.on ? "ON" : "OFF");
            eventCallback(report.on);
        }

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

// Initialize the audio subsystem.
void startAudio(CryEventCallback callback) {

    eventCallback = callback;

    logHeap("Before audio initialization");
    pcmQueue = xQueueCreate(kPcmQueueDepth, sizeof(AudioChunk));
    readySlices = xQueueCreate(1, sizeof(AudioSlice));
    sliceDone = xQueueCreate(1, sizeof(uint8_t));

    ESP_ERROR_CHECK(
        pcmQueue && readySlices && sliceDone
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
        static_cast<unsigned>(kModelWindowSamples)
    );

    ESP_LOGI(
        "AUDIO",
        "Target detection interval: %u ms",
        static_cast<unsigned>(
            kSliceSamples * 1000 / kSampleRate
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
        ) == pdPASS ? ESP_OK : ESP_FAIL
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

    ESP_LOGI("AUDIO", "Continuous inference: %u-byte PCM slice, %u queued chunks",
             static_cast<unsigned>(sizeof(slice)), kPcmQueueDepth);
    logHeap("After audio initialization");
    ESP_LOGI(
        "BABY_MONITOR",
        "Audio system ready"
    );
}