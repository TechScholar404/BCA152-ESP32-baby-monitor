#include "AppAudio.hpp"
#include "AppRmaker.hpp"

#include "app_network.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_system_ctrl.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

AppRmaker app_rmaker;

// Normal baby monitor operation.
constexpr bool PROVISIONING_TEST = false;

// Monitor available ESP32 memory.
void printMemory(const char* stage) {

    ESP_LOGI(
        "MEM",
        "%s | Free heap=%u | Largest block=%u | Minimum heap=%u",
        stage,
        (unsigned)esp_get_free_heap_size(),
        (unsigned)heap_caps_get_largest_free_block(
            MALLOC_CAP_8BIT
        ),
        (unsigned)esp_get_minimum_free_heap_size()
    );
}

// Display the ESP32 reset reason.
void printResetReason() {

    esp_reset_reason_t reason = esp_reset_reason();

    switch (reason) {

        case ESP_RST_POWERON:
            ESP_LOGI("SYSTEM", "Power-on reset");
            break;

        case ESP_RST_SW:
            ESP_LOGW("SYSTEM", "Software reset");
            break;

        case ESP_RST_PANIC:
            ESP_LOGE("SYSTEM", "System panic reset");
            break;

        case ESP_RST_INT_WDT:
            ESP_LOGE("SYSTEM", "Interrupt watchdog reset");
            break;

        case ESP_RST_TASK_WDT:
            ESP_LOGE("SYSTEM", "Task watchdog reset");
            break;

        case ESP_RST_BROWNOUT:
            ESP_LOGE("SYSTEM", "Brownout reset");
            break;

        default:
            ESP_LOGW(
                "SYSTEM",
                "Reset reason: %d",
                static_cast<int>(reason)
            );
            break;
    }
}

// Receive confirmed crying events from ActionTask.
void onCryChanged(bool crying) {

    if (crying) {

        ESP_LOGW(
            "ACTION",
            "EVENT: BABY CRYING STARTED"
        );

    } else {

        ESP_LOGI(
            "ACTION",
            "EVENT: BABY CRYING STOPPED"
        );
    }

    // Report the confirmed state to ESP RainMaker.
    esp_err_t err = app_rmaker.update(crying);

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Cry event reporting failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "RMAKER",
        "Baby crying update submitted: %s",
        crying ? "ON" : "OFF"
    );

    printMemory("After event reporting");
}

} // namespace

extern "C" void app_main(void) {

    ESP_LOGI(
        "BABY_MONITOR",
        "Starting Baby Monitor System"
    );

    printResetReason();
    printMemory("System startup");

    // Initialize non-volatile storage.
    esp_err_t err = nvs_flash_init();

    if (err != ESP_OK) {

        ESP_LOGE(
            "NVS",
            "Initialization failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "NVS",
        "Storage initialized"
    );

    // Initialize network manager.
    app_network_init();

    printMemory("Network initialized");

    // Initialize ESP RainMaker node and device.
    err = app_rmaker.init();

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Node initialization failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "RMAKER",
        "Baby monitor node initialized"
    );

    printMemory("RainMaker initialized");

    // Start ESP RainMaker agent.
    err = esp_rmaker_start();

    if (err != ESP_OK) {

        ESP_LOGE(
            "RMAKER",
            "Agent startup failed: %s",
            esp_err_to_name(err)
        );

        return;
    }

    ESP_LOGI(
        "RMAKER",
        "RainMaker agent started"
    );

    printMemory("Before network connection");

    // Start BLE provisioning or reconnect
    // using previously saved Wi-Fi credentials.
    ESP_LOGI(
        "NETWORK",
        "Starting network connection"
    );

    err = app_network_start(POP_TYPE_MAC);

    if (err != ESP_OK) {

        ESP_LOGE(
            "NETWORK",
            "Network startup failed: %s",
            esp_err_to_name(err)
        );

        printMemory("Network failure");

        return;
    }

    ESP_LOGI(
        "NETWORK",
        "Network startup returned successfully"
    );

    printMemory("After network startup");

    // Optional diagnostic mode.
    if (PROVISIONING_TEST) {

        ESP_LOGW(
            "BABY_MONITOR",
            "Provisioning test mode active"
        );

        while (true) {

            printMemory("Provisioning test");

            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }

    // Start the microphone and audio processing.
    ESP_LOGI(
        "AUDIO",
        "Starting audio processing"
    );

    // Start FeedTask, DetectTask and ActionTask.
    startAudio(onCryChanged);

    ESP_LOGI(
        "BABY_MONITOR",
        "Baby Monitor System Ready"
    );

    printMemory("Audio initialized");
}