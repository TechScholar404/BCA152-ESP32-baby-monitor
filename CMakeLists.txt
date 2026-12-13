cmake_minimum_required(VERSION 3.16.0)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(bca152-ESP32-baby-monitor)

# ESP RainMaker certificate generation
idf_build_get_property(IDF_ROOT IDF_PATH)

set(RMAKER_CERT_DIR
    "${CMAKE_SOURCE_DIR}/managed_components/espressif__esp_rainmaker/server_certs"
)

set(RMAKER_CERTS
    rmaker_mqtt_server.crt
    rmaker_claim_service_server.crt
    rmaker_ota_server.crt
)

foreach(CERT IN LISTS RMAKER_CERTS)

    if(NOT EXISTS "${RMAKER_CERT_DIR}/${CERT}")
        message(FATAL_ERROR
            "RainMaker certificate missing: ${CERT}"
        )
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}"
            "-DDATA_FILE=${RMAKER_CERT_DIR}/${CERT}"
            "-DSOURCE_FILE=${CMAKE_BINARY_DIR}/${CERT}.S"
            "-DFILE_TYPE=TEXT"
            -P "${IDF_ROOT}/tools/cmake/scripts/data_file_embed_asm.cmake"
        COMMAND_ERROR_IS_FATAL ANY
    )

    message(STATUS
        "RainMaker certificate generated: ${CERT}.S"
    )

endforeach()