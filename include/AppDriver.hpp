#pragma once

#include <cstddef>
#include <cstdint>

constexpr uint32_t kSampleRate = 16000;
constexpr size_t kChunkSamples = 128;

void micInit();
bool micRead(int16_t *pcm);
