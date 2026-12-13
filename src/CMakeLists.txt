idf_component_register(
    SRCS
        "main.cpp"
        "AppDriver.cpp"
        "AppAudio.cpp"
        "AppModel.cpp"

    INCLUDE_DIRS
        "../include"

    PRIV_REQUIRES
        log
        freertos
        esp_driver_i2s
        ei_model
)