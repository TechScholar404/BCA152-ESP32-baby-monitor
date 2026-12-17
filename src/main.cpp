#include "AppAudio.hpp"
#include "AppRmaker.hpp"
#include "AppUploader.hpp"

#include "app_network.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_system_ctrl.h"
#include "esp_rmaker_common_events.h"

#include "driver/gpio.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_event.h"

#include "nvs_flash.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

namespace {

constexpr const char* TAG = "BABY_MONITOR";

constexpr gpio_num_t kBoot = GPIO_NUM_0;

constexpr EventBits_t MQTT_CONNECTED_BIT = BIT0;

constexpr unsigned kMqttTimeoutMs = 60000;

AppRmaker app_rmaker;

EventGroupHandle_t networkEvents = nullptr;

// Memory allocation failure diagnostics
void allocationFailed(
    size_t requested_size,
    uint32_t caps,
    const char* function_name
) {
    ESP_EARLY_LOGE(
        "HEAP_FAIL",
        "Requested=%u bytes | Caps=0x%x | Function=%s",
        static_cast<unsigned>(requested_size),
        static_cast<unsigned>(caps),
        function_name
    );
}

// Configure serial monitor
void configureLogging() {

    esp_log_level_set("*", ESP_LOG_WARN);

    esp_log_level_set("BABY_MONITOR", ESP_LOG_INFO);
    esp_log_level_set("MODEL", ESP_LOG_INFO);
    esp_log_level_set("ACTION", ESP_LOG_INFO);
    esp_log_level_set("RMAKER", ESP_LOG_INFO);
    esp_log_level_set("UPLOADER", ESP_LOG_INFO);
    esp_log_level_set("BUTTON", ESP_LOG_INFO);
    esp_log_level_set("NETWORK", ESP_LOG_INFO);

    // Wi-Fi and QR provisioning
    esp_log_level_set("app_network", ESP_LOG_INFO);
    esp_log_level_set("app_wifi", ESP_LOG_INFO);

    // Memory and MQTT diagnostics
    esp_log_level_set("MEM", ESP_LOG_INFO);
    esp_log_level_set("mqtt_client", ESP_LOG_INFO);
    esp_log_level_set("esp-tls", ESP_LOG_INFO);
    esp_log_level_set("esp_mqtt_glue", ESP_LOG_INFO);
    esp_log_level_set("esp_rmaker_time", ESP_LOG_INFO);

    // Reduce repetitive audio messages
    esp_log_level_set("MIC", ESP_LOG_WARN);
    esp_log_level_set("AUDIO", ESP_LOG_WARN);
    esp_log_level_set("FEED", ESP_LOG_WARN);
    esp_log_level_set("DETECT", ESP_LOG_WARN);
}

// Display available internal memory
void printMemory(const char* stage) {

    constexpr uint32_t caps =
        MALLOC_CAP_INTERNAL |
        MALLOC_CAP_8BIT;

    ESP_LOGI(
        "MEM",
        "%s | Free=%u | Largest=%u | Minimum=%u",
        stage,
        static_cast<unsigned>(
            heap_caps_get_free_size(caps)
        ),
        static_cast<unsigned>(
            heap_caps_get_largest_free_block(caps)
        ),
        static_cast<unsigned>(
            heap_caps_get_minimum_free_size(caps)
        )
    );
}

// RainMaker MQTT event handler
void rainmakerEventHandler(
    void*,
    esp_event_base_t eventBase,
    int32_t eventId,
    void*
) {

    if (eventBase != RMAKER_COMMON_EVENT) {
        return;
    }

    switch (eventId) {

        case RMAKER_MQTT_EVENT_CONNECTED:

            xEventGroupSetBits(
                networkEvents,
                MQTT_CONNECTED_BIT
            );

            ESP_LOGI(
                "RMAKER",
                "MQTT CONNECTED"
            );

            break;

        case RMAKER_MQTT_EVENT_DISCONNECTED:

            xEventGroupClearBits(
                networkEvents,
                MQTT_CONNECTED_BIT
            );

            ESP_LOGW(
                "RMAKER",
                "MQTT DISCONNECTED - reconnecting"
            );

            break;

        case RMAKER_MQTT_EVENT_ERROR:

            ESP_LOGW(
                "RMAKER",
                "MQTT connection error"
            );

            break;

        default:
            break;
    }
}

// Wait for RainMaker MQTT connection
bool waitForRainMaker() {

    ESP_LOGI(
        "RMAKER",
        "Waiting for MQTT connection"
    );

    printMemory("Before MQTT wait");

    const EventBits_t bits =
        xEventGroupWaitBits(
            networkEvents,
            MQTT_CONNECTED_BIT,
            pdFALSE,
            pdTRUE,
            pdMS_TO_TICKS(kMqttTimeoutMs)
        );

    if ((bits & MQTT_CONNECTED_BIT) != 0) {

        ESP_LOGI(
            "RMAKER",
            "RainMaker cloud connection established"
        );

        printMemory("MQTT connected");

        return true;
    }

    ESP_LOGW(
        "RMAKER",
        "MQTT connection timeout"
    );

    ESP_LOGW(
        "RMAKER",
        "RainMaker will continue reconnecting"
    );

    printMemory("MQTT timeout");

    return false;
}

// Report crying status to RainMaker
void onCryChanged(bool crying) {

    if (crying) {

        ESP_LOGW(
            TAG,
            "BABY CRYING DETECTED"
        );

    } else {

        ESP_LOGI(
            TAG,
            "BABY CRYING ALERT CLEARED"
        );
    }

    const esp_err_t err =
        app_rmaker.update(crying);

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Reporting failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "RMAKER",
        "Baby crying update submitted: %s",
        crying ? "ON" : "OFF"
    );
}

// BOOT button task
void resetButtonTask(void*) {

    const TickType_t poll =
        pdMS_TO_TICKS(20);

    const TickType_t hold =
        pdMS_TO_TICKS(5000);

    ESP_LOGI(
        "BUTTON",
        "Short press: Edge Impulse recording"
    );

    ESP_LOGI(
        "BUTTON",
        "Long press: Wi-Fi provisioning reset"
    );

    unsigned released = 0;

    // Ignore BOOT if held during startup
    while (released < 3) {

        vTaskDelay(poll);

        released =
            gpio_get_level(kBoot)
                ? released + 1
                : 0;
    }

    while (true) {

        if (gpio_get_level(kBoot) != 0) {

            vTaskDelay(poll);
            continue;
        }

        // Button debounce
        vTaskDelay(pdMS_TO_TICKS(40));

        if (gpio_get_level(kBoot) != 0) {
            continue;
        }

        const TickType_t pressedAt =
            xTaskGetTickCount();

        bool longPress = false;

        while (gpio_get_level(kBoot) == 0) {

            if (
                !longPress &&
                xTaskGetTickCount() - pressedAt
                    >= hold
            ) {

                longPress = true;

                ESP_LOGW(
                    "BUTTON",
                    "Release BOOT to reset Wi-Fi"
                );
            }

            vTaskDelay(poll);
        }

        released = 0;

        while (released < 3) {

            vTaskDelay(poll);

            released =
                gpio_get_level(kBoot)
                    ? released + 1
                    : 0;
        }

        if (longPress) {

            // Reset Wi-Fi credentials only
            const esp_err_t err =
                esp_rmaker_wifi_reset(1, 3);

            if (err == ESP_OK) {

                ESP_LOGW(
                    "BUTTON",
                    "Wi-Fi reset requested"
                );

                vTaskDelay(
                    pdMS_TO_TICKS(10000)
                );

            } else {

                ESP_LOGE(
                    "BUTTON",
                    "Wi-Fi reset failed: %s",
                    esp_err_to_name(err)
                );
            }

        } else {

            // Start or stop recording
            AppUploader::instance().toggle();
        }
    }
}

// Initialize BOOT button
esp_err_t initResetButton() {

    gpio_config_t config = {};

    config.pin_bit_mask =
        1ULL << kBoot;

    config.mode = GPIO_MODE_INPUT;

    config.pull_up_en =
        GPIO_PULLUP_ENABLE;

    config.pull_down_en =
        GPIO_PULLDOWN_DISABLE;

    config.intr_type =
        GPIO_INTR_DISABLE;

    const esp_err_t err =
        gpio_config(&config);

    if (err != ESP_OK) {
        return err;
    }

    return xTaskCreate(
        resetButtonTask,
        "WifiReset",
        4096,
        nullptr,
        2,
        nullptr
    ) == pdPASS
        ? ESP_OK
        : ESP_ERR_NO_MEM;
}

} // namespace

extern "C" void app_main(void) {

    // Register memory allocation diagnostics
    heap_caps_register_failed_alloc_callback(
        allocationFailed
    );

    configureLogging();

    ESP_LOGI(TAG, "================================");
    ESP_LOGI(TAG, "BCA152 LABORATORY 6");
    ESP_LOGI(TAG, "ESP32 BABY MONITOR SYSTEM");
    ESP_LOGI(TAG, "================================");

    printMemory("System startup");

    // Initialize storage without erasing credentials
    esp_err_t err = nvs_flash_init();

    if (err != ESP_OK) {

        ESP_LOGE(
            "NVS",
            "Initialization failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(TAG, "Storage initialized");

    // Initialize Wi-Fi and BLE provisioning
    app_network_init();

    ESP_LOGI(
        "NETWORK",
        "Network initialized"
    );

    // Create MQTT connection event group
    networkEvents = xEventGroupCreate();

    if (!networkEvents) {

        ESP_LOGE(
            "RMAKER",
            "Event group allocation failed"
        );

        return;
    }

    // Register RainMaker events before startup
    err = esp_event_handler_register(
        RMAKER_COMMON_EVENT,
        ESP_EVENT_ANY_ID,
        rainmakerEventHandler,
        nullptr
    );

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Event registration failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    printMemory("Network initialized");

    // Initialize RainMaker node
    err = app_rmaker.init();

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Initialization failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "RMAKER",
        "Baby Monitor node initialized"
    );

    // Start RainMaker agent
    err = esp_rmaker_start();

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Startup failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "RMAKER",
        "RainMaker agent started"
    );

    // Initialize BOOT button
    err = initResetButton();

    if (err != ESP_OK) {

        ESP_LOGE(
            "BUTTON",
            "Initialization failed: %s",
            esp_err_to_name(err)
        );
    }

    // Start Wi-Fi and QR provisioning
    ESP_LOGI(
        "NETWORK",
        "Starting Wi-Fi provisioning"
    );

    err = app_network_start(POP_TYPE_MAC);

    if (err != ESP_OK) {

        ESP_LOGE(
            "NETWORK",
            "Network startup failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "NETWORK",
        "Network connected"
    );

    printMemory("After network startup");

    // Prioritize RainMaker MQTT connection
    const bool mqttConnected =
        waitForRainMaker();

    if (mqttConnected) {

        ESP_LOGI(
            "RMAKER",
            "Node connected to MQTT broker"
        );

    } else {

        ESP_LOGW(
            TAG,
            "Starting local detection while cloud reconnects"
        );
    }

    // Allow background startup work to settle
    vTaskDelay(pdMS_TO_TICKS(3000));

    printMemory("Before Edge Impulse startup");

    // Initialize Edge Impulse dataset uploader
    AppUploader::instance().begin();

    printMemory("After uploader initialization");

    // Initialize microphone and AI inference
    ESP_LOGI(
        TAG,
        "Starting Edge Impulse AI detection"
    );

    startAudio(onCryChanged);

    printMemory("After audio initialization");

    ESP_LOGI(TAG, "================================");
    ESP_LOGI(TAG, "BABY MONITOR SYSTEM READY");
    ESP_LOGI(TAG, "Listening for baby crying");
    ESP_LOGI(TAG, "================================");

    ESP_LOGI(
        "BUTTON",
        "Short BOOT press: recording session"
    );

    ESP_LOGI(
        "BUTTON",
        "Hold BOOT 5 seconds: reset Wi-Fi"
    );
}