#include "AppUploader.hpp"
#include "AppDriver.hpp"
#include "ei_secrets.h"

#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_wifi.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <algorithm>

namespace {

constexpr char TAG[] = "UPLOADER";

constexpr char boundary[] =
    "BabyMonitorWavBoundary2026";

constexpr char url[] =
    "https://ingestion.edgeimpulse.com/api/training/files";

constexpr size_t shortSamples = 48000;

constexpr uint32_t caps =
    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;

static_assert(kSampleRate == 16000);
static_assert(kChunkSamples == 128);

void memoryLog() {

    ESP_LOGI(
        TAG,
        "Internal free=%u | Largest block=%u",
        static_cast<unsigned>(
            heap_caps_get_free_size(caps)
        ),
        static_cast<unsigned>(
            heap_caps_get_largest_free_block(caps)
        )
    );
}

void le(uint8_t* p, uint32_t v, unsigned n) {

    for (unsigned i = 0; i < n; ++i) {
        p[i] = uint8_t(v >> (8 * i));
    }
}

void wav(uint8_t* h, size_t samples) {

    uint32_t bytes = samples * 2;

    memcpy(h, "RIFF", 4);
    le(h + 4, 36 + bytes, 4);

    memcpy(h + 8, "WAVEfmt ", 8);

    le(h + 16, 16, 4);
    le(h + 20, 1, 2);
    le(h + 22, 1, 2);
    le(h + 24, 16000, 4);
    le(h + 28, 32000, 4);
    le(h + 32, 2, 2);
    le(h + 34, 16, 2);

    memcpy(h + 36, "data", 4);
    le(h + 40, bytes, 4);
}

bool writeAll(
    esp_http_client_handle_t h,
    const void* data,
    size_t n
) {

    auto p = static_cast<const char*>(data);

    while (n) {

        int k = esp_http_client_write(
            h,
            p,
            static_cast<int>(n)
        );

        if (k <= 0) {
            return false;
        }

        p += k;
        n -= k;
    }

    return true;
}

} // namespace

AppUploader& AppUploader::instance() {

    static AppUploader uploader;
    return uploader;
}

void AppUploader::begin() {

    if (ready_.load()) {
        return;
    }

    psram_ = nullptr;

    ready_.store(true);

    ESP_LOGI(
        TAG,
        "Edge Impulse uploader initialized"
    );

    ESP_LOGI(
        TAG,
        "Recording duration: 3 seconds"
    );

    ESP_LOGI(
        TAG,
        "Upload task allocated on demand"
    );

    ESP_LOGI(
        TAG,
        "Press BOOT to start recording"
    );

    memoryLog();
}

void AppUploader::toggle() {

    if (!ready_.load()) {

        ESP_LOGW(TAG, "Uploader not ready");
        return;
    }

    if (active_.load()) {

        stop_.store(true);

        ESP_LOGI(
            TAG,
            "Stop requested after current clip"
        );

        return;
    }

    if (
        heap_caps_get_free_size(caps) < 80000 ||
        heap_caps_get_largest_free_block(caps) < 30000
    ) {

        ESP_LOGW(
            TAG,
            "Insufficient memory for HTTPS recording"
        );

        memoryLog();
        return;
    }

    if (!queue_) {

        queue_ = xQueueCreateStatic(
            16,
            sizeof(Chunk),
            queueStorage_,
            &queueControl_
        );

        if (!queue_) {

            ESP_LOGE(
                TAG,
                "Queue creation failed"
            );

            return;
        }
    }

    if (!task_) {

        if (
            xTaskCreate(
                taskEntry,
                "Uploader",
                12288,
                this,
                2,
                &task_
            ) != pdPASS
        ) {

            task_ = nullptr;

            ESP_LOGE(
                TAG,
                "Uploader task creation failed"
            );

            return;
        }
    }

    stop_.store(false);
    active_.store(true);

    xTaskNotifyGive(task_);
}

void AppUploader::audioGap() {

    portENTER_CRITICAL(&mux_);

    if (recording_) {

        gap_ = true;
        recording_ = false;
    }

    portEXIT_CRITICAL(&mux_);
}

void AppUploader::feed(
    const int16_t* pcm,
    size_t count
) {

    if (
        !ready_.load() ||
        !active_.load() ||
        !pcm ||
        count != 128
    ) {
        return;
    }

    portENTER_CRITICAL(&mux_);

    bool shouldSend =
        recording_ &&
        !gap_ &&
        captured_ + count <= target_;

    portEXIT_CRITICAL(&mux_);

    if (!shouldSend) {
        return;
    }

    Chunk chunk;

    memcpy(
        chunk.pcm,
        pcm,
        sizeof(chunk.pcm)
    );

    // Do not call the queue API while holding
    // the application critical section.

    bool queued =
        xQueueSend(
            queue_,
            &chunk,
            0
        ) == pdPASS;

    portENTER_CRITICAL(&mux_);

    if (recording_) {

        if (!queued) {

            gap_ = true;
            recording_ = false;

        } else {

            captured_ += count;

            if (captured_ >= target_) {
                recording_ = false;
            }
        }
    }

    portEXIT_CRITICAL(&mux_);
}

void AppUploader::taskEntry(void* arg) {

    static_cast<AppUploader*>(arg)->run();
}

void AppUploader::run() {

    while (true) {

        ulTaskNotifyTake(
            pdTRUE,
            portMAX_DELAY
        );

        ESP_LOGI(
            TAG,
            "SESSION START - label '%s'",
            EI_UPLOAD_LABEL
        );

        ESP_LOGI(
            TAG,
            "Starting in 3 seconds..."
        );

        vTaskDelay(pdMS_TO_TICKS(3000));

        unsigned ok = 0;
        unsigned failed = 0;
        unsigned attempts = 0;

        while (
            !stop_.load() &&
            attempts < EI_MAX_CLIPS &&
            failed < 2
        ) {

            ++attempts;

            if (upload(attempts)) {

                ++ok;
                failed = 0;

                ESP_LOGI(
                    TAG,
                    "Upload OK (%u this session)",
                    ok
                );

            } else {

                ++failed;

                ESP_LOGW(
                    TAG,
                    "Upload failed (%u consecutive)",
                    failed
                );
            }

            if (
                !stop_.load() &&
                attempts < EI_MAX_CLIPS &&
                failed < 2
            ) {

                vTaskDelay(
                    pdMS_TO_TICKS(2000)
                );
            }
        }

        ESP_LOGI(
            TAG,
            "Session ended: %u successful of %u clips",
            ok,
            attempts
        );

        active_.store(false);

        memoryLog();

        ESP_LOGI(
            TAG,
            "Press BOOT to start another session"
        );
    }
}

bool AppUploader::upload(unsigned clip) {

    memoryLog();

    wifi_ap_record_t ap{};

    if (
        esp_wifi_sta_get_ap_info(&ap) != ESP_OK
    ) {

        ESP_LOGW(TAG, "Wi-Fi not connected");
        return false;
    }

    if (time(nullptr) < 1700000000) {

        ESP_LOGW(TAG, "System time not synchronized");
        return false;
    }

    if (
        heap_caps_get_free_size(caps) < 60000 ||
        heap_caps_get_largest_free_block(caps) < 20000
    ) {

        ESP_LOGW(
            TAG,
            "Insufficient memory for upload"
        );

        return false;
    }

    if (
        strlen(EI_API_KEY) == 0 ||
        strcmp(
            EI_API_KEY,
            "YOUR_EDGE_IMPULSE_API_KEY"
        ) == 0 ||
        strcmp(
            EI_API_KEY,
            "PASTE_YOUR_ACTUAL_API_KEY_HERE"
        ) == 0
    ) {

        ESP_LOGE(
            TAG,
            "Configure your Edge Impulse API key"
        );

        return false;
    }

    if (
        strcmp(EI_UPLOAD_LABEL, "noise") != 0 &&
        strcmp(EI_UPLOAD_LABEL, "crying") != 0
    ) {

        ESP_LOGE(TAG, "Invalid recording label");
        return false;
    }

    const size_t samples = shortSamples;

    char prefix[256];
    char suffix[64];
    char contentType[96];

    int pre = snprintf(
        prefix,
        sizeof(prefix),
        "--%s\r\n"
        "Content-Disposition: form-data; "
        "name=\"data\"; "
        "filename=\"%s.board%lld_%u.wav\"\r\n"
        "Content-Type: audio/wav\r\n\r\n",
        boundary,
        EI_UPLOAD_LABEL,
        static_cast<long long>(time(nullptr)),
        clip
    );

    int post = snprintf(
        suffix,
        sizeof(suffix),
        "\r\n--%s--\r\n",
        boundary
    );

    snprintf(
        contentType,
        sizeof(contentType),
        "multipart/form-data; boundary=%s",
        boundary
    );

    if (
        pre < 0 ||
        pre >= static_cast<int>(sizeof(prefix)) ||
        post < 0 ||
        post >= static_cast<int>(sizeof(suffix))
    ) {
        return false;
    }

    uint8_t header[44];

    wav(header, samples);

    auto startCapture = [&]() {

        xQueueReset(queue_);

        portENTER_CRITICAL(&mux_);

        target_ = samples;
        captured_ = 0;
        gap_ = false;
        recording_ = true;

        portEXIT_CRITICAL(&mux_);

        ESP_LOGI(
            TAG,
            "RECORDING NOW (clip %u)",
            clip
        );
    };

    auto finishCapture = [&]() {

        portENTER_CRITICAL(&mux_);

        recording_ = false;

        bool valid =
            !gap_ &&
            captured_ == samples;

        portEXIT_CRITICAL(&mux_);

        return valid;
    };

    esp_http_client_config_t cfg{};

    cfg.url = url;
    cfg.method = HTTP_METHOD_POST;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = 30000;
    cfg.disable_auto_redirect = true;

    auto h = esp_http_client_init(&cfg);

    if (!h) {

        ESP_LOGE(
            TAG,
            "HTTP client initialization failed"
        );

        return false;
    }

    bool success = false;

    do {

        if (
            esp_http_client_set_header(
                h,
                "Content-Type",
                contentType
            ) != ESP_OK ||

            esp_http_client_set_header(
                h,
                "x-api-key",
                EI_API_KEY
            ) != ESP_OK ||

            esp_http_client_set_header(
                h,
                "x-label",
                EI_UPLOAD_LABEL
            ) != ESP_OK
        ) {
            break;
        }

        if (
            esp_http_client_open(
                h,
                pre + 44 + samples * 2 + post
            ) != ESP_OK
        ) {

            ESP_LOGE(
                TAG,
                "HTTPS connection failed"
            );

            break;
        }

        if (
            !writeAll(h, prefix, pre) ||
            !writeAll(h, header, 44)
        ) {
            break;
        }

        startCapture();

        bool sent = true;

        for (
            size_t i = 0;
            i < samples;
            i += 128
        ) {

            Chunk chunk;

            if (
                xQueueReceive(
                    queue_,
                    &chunk,
                    pdMS_TO_TICKS(1000)
                ) != pdTRUE ||

                !writeAll(
                    h,
                    chunk.pcm,
                    sizeof(chunk.pcm)
                )
            ) {

                sent = false;
                break;
            }
        }

        // Allow the producer to finish accounting
        // for the final queued chunk.

        if (sent) {
            vTaskDelay(1);
        }

        sent = finishCapture() && sent;

        if (!sent) {

            ESP_LOGW(
                TAG,
                "Incomplete recording or audio gap"
            );

            break;
        }

        if (!writeAll(h, suffix, post)) {
            break;
        }

        if (
            esp_http_client_fetch_headers(h) < 0
        ) {
            break;
        }

        int status =
            esp_http_client_get_status_code(h);

        ESP_LOGI(
            TAG,
            "Server replied: HTTP %d",
            status
        );

        success =
            status >= 200 &&
            status < 300;

    } while (false);

    esp_http_client_close(h);
    esp_http_client_cleanup(h);

    memoryLog();

    return success;
}