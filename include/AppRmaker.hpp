#pragma once

#include "esp_err.h"
#include "esp_rmaker_core.h"

class AppRmaker {
public:
    esp_err_t init();
    esp_err_t update(bool crying);

private:
    esp_rmaker_node_t* m_rmaker_node = nullptr;
    esp_rmaker_device_t* m_device = nullptr;
    esp_rmaker_param_t* m_cry_param = nullptr;
};