#pragma once

#include <cstddef>
#include <cstdint>
#include <atomic>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define EI_MAX_CLIPS 20

class AppUploader {

public:

    static AppUploader& instance();

    void begin();
    void toggle();

    void feed(
        const int16_t* pcm,
        size_t count
    );

    void audioGap();

private:

    static void taskEntry(void* arg);

    void run();

    bool upload(unsigned clip);

    struct Chunk {
        int16_t pcm[128];
    };

    QueueHandle_t queue_ = nullptr;

    StaticQueue_t queueControl_{};

    alignas(4)
    uint8_t queueStorage_[
        16 * sizeof(Chunk)
    ]{};

    TaskHandle_t task_ = nullptr;

    std::atomic<bool> ready_{false};
    std::atomic<bool> active_{false};
    std::atomic<bool> stop_{false};

    portMUX_TYPE mux_ =
        portMUX_INITIALIZER_UNLOCKED;

    bool recording_ = false;
    bool gap_ = false;

    size_t captured_ = 0;
    size_t target_ = 0;

    int16_t* psram_ = nullptr;
};