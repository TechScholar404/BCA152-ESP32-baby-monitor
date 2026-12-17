
#include "AppRmaker.hpp"

#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rmaker_core.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_types.h"
#include "esp_rmaker_utils.h"

namespace {
    constexpr char TAG[] = "RMAKER";
}

// Initialize ESP RainMaker node.
esp_err_t AppRmaker::init()
{
    ESP_LOGI(TAG, "Initializing RainMaker");

#ifdef CONFIG_ESP_RMAKER_DEF_TIMEZONE
    ESP_ERROR_CHECK(
        esp_rmaker_time_set_timezone(
            CONFIG_ESP_RMAKER_DEF_TIMEZONE
        )
    );
#endif

    // Configure RainMaker.
    esp_rmaker_config_t rainmaker_cfg = {};
    rainmaker_cfg.enable_time_sync = true;

    // Create the baby monitor node.
    m_rmaker_node = esp_rmaker_node_init(
        &rainmaker_cfg,
        "Baby node",
        "esp.node.sensor"
    );

    if (m_rmaker_node == nullptr) {
        ESP_LOGE(TAG, "Node initialization failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Node created: Baby node");

    // Create a virtual motion sensor for Alexa integration.
    m_device = esp_rmaker_device_create(
        "Cry sensor",
        "esp.device.motion-sensor",
        this
    );

    if (m_device == nullptr) {
        ESP_LOGE(TAG, "Device creation failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Device created: Cry sensor");

    // Create device name parameter.
    esp_rmaker_param_t* name =
        esp_rmaker_name_param_create(
            ESP_RMAKER_DEF_NAME_PARAM,
            "Cry sensor"
        );

    if (name == nullptr) {
        ESP_LOGE(TAG, "Name parameter creation failed");
        return ESP_FAIL;
    }

    ESP_ERROR_CHECK(
        esp_rmaker_device_add_param(
            m_device,
            name
        )
    );

    // Create read-only crying detection parameter.
    // Alexa will interpret crying as virtual motion.
    m_cry_param = esp_rmaker_param_create(
        "Baby crying",
        "esp.param.motion-detection-state",
        esp_rmaker_bool(false),
        PROP_FLAG_READ
    );

    if (m_cry_param == nullptr) {
        ESP_LOGE(TAG, "Crying parameter creation failed");
        return ESP_FAIL;
    }

    // Configure mobile application UI.
    ESP_ERROR_CHECK(
        esp_rmaker_param_add_ui_type(
            m_cry_param,
            ESP_RMAKER_UI_TOGGLE
        )
    );

    // Add crying parameter to device.
    ESP_ERROR_CHECK(
        esp_rmaker_device_add_param(
            m_device,
            m_cry_param
        )
    );

    // Assign primary device parameter.
    ESP_ERROR_CHECK(
        esp_rmaker_device_assign_primary_param(
            m_device,
            m_cry_param
        )
    );

    // Register device under RainMaker node.
    ESP_ERROR_CHECK(
        esp_rmaker_node_add_device(
            m_rmaker_node,
            m_device
        )
    );

    ESP_LOGI(
        TAG,
        "Parameter created: Baby crying = false"
    );

    ESP_LOGI(
        TAG,
        "Local RainMaker configuration ready"
    );

    return ESP_OK;
}

// Report confirmed baby crying events.
esp_err_t AppRmaker::update(bool crying)
{
    if (m_cry_param == nullptr) {
        ESP_LOGE(TAG, "Crying parameter not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Update RainMaker cloud and virtual sensor state.
    esp_err_t err =
        esp_rmaker_param_update_and_report(
            m_cry_param,
            esp_rmaker_bool(crying)
        );

    if (err != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Parameter update failed: %s",
            esp_err_to_name(err)
        );

        return err;
    }

    ESP_LOGI(
        TAG,
        "Baby crying = %s",
        crying ? "ON" : "OFF"
    );

    // Send a mobile notification when crying starts.
    if (crying) {

        err = esp_rmaker_raise_alert("crying");

        if (err != ESP_OK) {
            ESP_LOGE(
                TAG,
                "Alert failed: %s",
                esp_err_to_name(err)
            );

            return err;
        }

        ESP_LOGI(
            TAG,
            "Baby crying alert submitted"
        );
    }

    return ESP_OK;
}
