#include "AppRmaker.hpp"

#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_rmaker_standard_params.h"
#include "esp_rmaker_standard_types.h"
#include "esp_rmaker_utils.h"

static constexpr char TAG[] = "RMAKER";

esp_err_t AppRmaker::init() {

    ESP_LOGI(TAG, "Initializing RainMaker");

    // Configure the timezone.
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

    // Create the Baby Monitor node.
    m_rmaker_node = esp_rmaker_node_init(
        &rainmaker_cfg,
        "Baby node",
        "esp.node.sensor"
    );

    if (!m_rmaker_node) {
        ESP_LOGE(TAG, "Node initialization failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Node created: Baby node");

    // Create the Cry sensor device.
    m_device = esp_rmaker_device_create(
        "Cry sensor",
        "esp.device.sensor",
        this
    );

    if (!m_device) {
        ESP_LOGE(TAG, "Device creation failed");
        return ESP_FAIL;
    }

    // Add the device name parameter.
    esp_rmaker_param_t* name =
        esp_rmaker_name_param_create(
            ESP_RMAKER_DEF_NAME_PARAM,
            "Cry sensor"
        );

    if (!name) {
        ESP_LOGE(TAG, "Name parameter creation failed");
        return ESP_FAIL;
    }

    ESP_ERROR_CHECK(
        esp_rmaker_device_add_param(m_device, name)
    );

    // Create the read-only baby crying parameter.
    m_cry_param = esp_rmaker_param_create(
        "Baby crying",
        "esp.param.toggle",
        esp_rmaker_bool(false),
        PROP_FLAG_READ
    );

    if (!m_cry_param) {
        ESP_LOGE(TAG, "Crying parameter creation failed");
        return ESP_FAIL;
    }

    // Configure the mobile application UI.
    ESP_ERROR_CHECK(
        esp_rmaker_param_add_ui_type(
            m_cry_param,
            ESP_RMAKER_UI_TOGGLE
        )
    );

    ESP_ERROR_CHECK(
        esp_rmaker_device_add_param(
            m_device,
            m_cry_param
        )
    );

    ESP_ERROR_CHECK(
        esp_rmaker_device_assign_primary_param(
            m_device,
            m_cry_param
        )
    );

    // Attach the device to the RainMaker node.
    ESP_ERROR_CHECK(
        esp_rmaker_node_add_device(
            m_rmaker_node,
            m_device
        )
    );

    ESP_LOGI(TAG, "Device created: Cry sensor");

    ESP_LOGI(
        TAG,
        "Parameter created: Baby crying = false (read-only)"
    );

    ESP_LOGI(TAG, "Local RainMaker configuration ready");

    return ESP_OK;
}