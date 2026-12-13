idf_component_register(
    SRCS
        "main.cpp"
        "AppDriver.cpp"
        "AppAudio.cpp"
        "AppModel.cpp"
        "AppRmaker.cpp"

    INCLUDE_DIRS
        "."
        "../include"

    PRIV_REQUIRES
        log
        freertos
        esp_driver_i2s
        esp_timer
        ei_model
        nvs_flash
        esp_event
        esp_netif
        esp_wifi
)