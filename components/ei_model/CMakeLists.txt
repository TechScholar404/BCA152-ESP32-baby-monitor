if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(
        PRIV_REQUIRES esp_timer freertos log heap
    )
    return()
endif()

# Edge Impulse SDK directories
set(MODEL_FOLDER "${CMAKE_CURRENT_LIST_DIR}")
set(EI_SDK_FOLDER "${MODEL_FOLDER}/edge-impulse-sdk")

# Include directories
set(include_dirs
    "${MODEL_FOLDER}"
    "${MODEL_FOLDER}/tflite-model"
    "${MODEL_FOLDER}/model-parameters"
    "${EI_SDK_FOLDER}"
    "${EI_SDK_FOLDER}/porting/espressif/esp-dsp/modules/fft/include"
    "${EI_SDK_FOLDER}/porting/espressif/esp-dsp/modules/common/include"
)

include("${EI_SDK_FOLDER}/cmake/utils.cmake")

# Collect Edge Impulse SDK source files
RECURSIVE_FIND_FILE_EXCLUDE_DIR(
    SOURCE_FILES "${EI_SDK_FOLDER}" "CMSIS" "*.cpp"
)

RECURSIVE_FIND_FILE_EXCLUDE_DIR(
    MODEL_FILES "${MODEL_FOLDER}/tflite-model" "CMSIS" "*.cpp"
)

RECURSIVE_FIND_FILE_EXCLUDE_DIR(
    CC_FILES "${EI_SDK_FOLDER}" "CMSIS" "*.cc"
)

RECURSIVE_FIND_FILE_EXCLUDE_DIR(
    C_FILES "${EI_SDK_FOLDER}" "CMSIS" "*.c"
)

# Espressif neural network optimization
RECURSIVE_FIND_FILE_EXCLUDE_DIR(
    S_FILES_ESP_NN
    "${EI_SDK_FOLDER}/porting/espressif/ESP-NN"
    "CMSIS" "*.s"
)

# Espressif digital signal processing
RECURSIVE_FIND_FILE_EXCLUDE_DIR(
    S_FILES_ESP_DSP
    "${EI_SDK_FOLDER}/porting/espressif/esp-dsp/modules/fft"
    "CMSIS" "*.s"
)

# Combine source files
list(APPEND SOURCE_FILES
    ${C_FILES}
    ${CC_FILES}
    ${MODEL_FILES}
    ${S_FILES_ESP_NN}
    ${S_FILES_ESP_DSP}
)

# Register ESP-IDF component
idf_component_register(
    SRCS ${SOURCE_FILES}
    INCLUDE_DIRS ${include_dirs}
    PRIV_REQUIRES esp_timer freertos log heap
)

# Enable ESP32 optimizations
target_compile_definitions(${COMPONENT_LIB} PUBLIC
    EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1
    EIDSP_USE_ESP_DSP=1
)

# C++17 and GCC 15 compatibility
target_compile_options(${COMPONENT_LIB} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>
    $<$<COMPILE_LANGUAGE:CXX>:-Wno-error=missing-field-initializers>
)
