#pragma once

#include <cstddef>
#include <cstdint>

// Verified against the exported 16 kHz, four-slice model metadata.
constexpr size_t kModelWindowSamples = 16000;
constexpr size_t kModelSliceSamples = 4000;

struct AudioPrediction {
    float crying;
    float noise;
    uint32_t dsp_ms;
    uint32_t inference_ms;
};

enum class ClassificationStatus {
    WarmingUp,
    Ready,
    Failed
};

// Only ActionTask may use the classifier and reset its rolling state.
void resetAudioClassifier();
ClassificationStatus classifyAudioSlice(
    const int16_t* samples,
    size_t count,
    AudioPrediction& prediction
);
