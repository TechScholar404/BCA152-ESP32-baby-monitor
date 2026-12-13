#include "AppAudio.hpp"
#include "AppDriver.hpp"
#include "AppModel.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "esp_err.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace {

constexpr size_t kWindowSamples = 16000;
constexpr size_t kHopSamples = 4000;
constexpr uint8_t kBufferCount = 2;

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
    kHopSamples * 4 == kWindowSamples,
    "Expected 75% overlap"
);

struct AudioWindow {
    uint8_t index;
    uint32_t sequence;
};

struct AudioChunk {
    uint32_t sequence;
    int16_t pcm[kChunkSamples];
};

constexpr unsigned kPcmQueueDepth = 16;
QueueHandle_t pcmQueue = nullptr;
CryEventCallback eventCallback = nullptr;

int16_t buffers[kBufferCount][kWindowSamples];

QueueHandle_t freeBuffers = nullptr;
QueueHandle_t readyBuffers = nullptr;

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

void returnBuffer(uint8_t index) {

    ESP_ERROR_CHECK(
        xQueueSend(freeBuffers, &index, 0) == pdPASS
            ? ESP_OK
            : ESP_FAIL
    );
}

void logAudioQuality(const int16_t *pcm) {

    if (!kAudioDiagnostics) {
        return;
    }

    double sum = 0.0;
    double sumSquares = 0.0;

    int peak = 0;
    unsigned clipped = 0;

    for (size_t i = 0; i < kWindowSamples; ++i) {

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
        std::sqrt(sumSquares / kWindowSamples),
        sum / kWindowSamples,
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

// DetectTask prepares time-ordered audio windows for the inference task.
void DetectTask(void *) {
    AudioChunk chunk{};
    int active = -1;
    size_t used = 0;
    uint32_t windowSequence = 0;
    uint32_t previousChunk = 0;
    bool havePrevious = false;
    bool warned = false;

    ESP_LOGI("DETECT", "DetectTask started");

    while (true) {
        if (xQueueReceive(pcmQueue, &chunk, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        if (havePrevious && chunk.sequence != previousChunk + 1u) {
            if (active >= 0) {
                returnBuffer(static_cast<uint8_t>(active));
            }
            active = -1;
            used = 0;
            ++windowSequence;
            ESP_LOGW("DETECT", "PCM gap; restarting audio window");
        }

        previousChunk = chunk.sequence;
        havePrevious = true;

        for (size_t i = 0; i < kChunkSamples; ++i) {
            if (active < 0) {
                uint8_t index;
                if (xQueueReceive(freeBuffers, &index, 0) != pdTRUE) {
                    if (!warned) {
                        ESP_LOGW("DETECT", "No free audio buffer; dropping audio");
                        ++windowSequence;
                        warned = true;
                    }
                    break;
                }
                active = index;
                used = 0;
                warned = false;
            }

            buffers[active][used++] = chunk.pcm[i];
            if (used != kWindowSamples) {
                continue;
            }

            const uint8_t completed = static_cast<uint8_t>(active);
            AudioWindow frame{completed, windowSequence++};

            // Preserve 75% overlap before handing ownership to ActionTask.
            uint8_t next;
            if (xQueueReceive(freeBuffers, &next, 0) == pdTRUE) {
                std::memcpy(buffers[next],
                            buffers[completed] + kHopSamples,
                            (kWindowSamples - kHopSamples) * sizeof(int16_t));
                active = next;
                used = kWindowSamples - kHopSamples;
            } else {
                active = -1;
                used = 0;
                ++windowSequence;
                ESP_LOGW("DETECT", "Overlap unavailable; restarting window");
            }

            ESP_ERROR_CHECK(
                xQueueSend(readyBuffers, &frame, 0) == pdPASS
                    ? ESP_OK : ESP_FAIL
            );
        }
    }
}

// Events are emitted only when the confirmed state changes.
// Unknown/uncertain results never manufacture a false clearing event.
bool updateCryEvent(CryState state, bool &reportedCrying) {
    if (state == CryState::Uncertain) {
        return false;
    }
    const bool crying = (state == CryState::Crying);
    if (crying == reportedCrying) {
        return false;
    }
    reportedCrying = crying;
    return true;
}

void ActionTask(void *) {

    CryConfirmation confirmation;
    bool reportedCrying = false;

    uint32_t previousSequence = 0;
    bool havePrevious = false;

    ESP_LOGI("ACTION", "ActionTask started");

    while (true) {

        AudioWindow frame{};

        if (xQueueReceive(
                readyBuffers,
                &frame,
                portMAX_DELAY
            ) != pdTRUE) {

            continue;
        }

        if (havePrevious &&
            frame.sequence != previousSequence + 1u) {

            confirmation.reset();

            ESP_LOGW(
                "ACTION",
                "Audio discontinuity; confirmation reset"
            );
        }

        previousSequence = frame.sequence;
        havePrevious = true;

        logAudioQuality(buffers[frame.index]);

        AudioPrediction result{};

        const bool success = classifyAudio(
            buffers[frame.index],
            kWindowSamples,
            result
        );

        returnBuffer(frame.index);

        if (!success ||
            !std::isfinite(result.crying) ||
            !std::isfinite(result.noise)) {

            confirmation.reset();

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

        if (updateCryEvent(state, reportedCrying) && eventCallback) {
            eventCallback(reportedCrying);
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

    pcmQueue = xQueueCreate(kPcmQueueDepth, sizeof(AudioChunk));

    freeBuffers = xQueueCreate(
        kBufferCount,
        sizeof(uint8_t)
    );

    readyBuffers = xQueueCreate(
        kBufferCount,
        sizeof(AudioWindow)
    );

    ESP_ERROR_CHECK(
        pcmQueue && freeBuffers && readyBuffers
            ? ESP_OK
            : ESP_ERR_NO_MEM
    );

    for (uint8_t i = 0; i < kBufferCount; ++i) {
        returnBuffer(i);
    }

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
        "Window size: %u samples",
        static_cast<unsigned>(kWindowSamples)
    );

    ESP_LOGI(
        "AUDIO",
        "Target detection interval: %u ms",
        static_cast<unsigned>(
            kHopSamples * 1000 / kSampleRate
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

    ESP_LOGI(
        "BABY_MONITOR",
        "Audio system ready"
    );
}