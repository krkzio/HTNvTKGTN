if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/secrets.h")
    message(FATAL_ERROR "Chép main/secrets.example.h thành main/secrets.h và điền giá trị")
endif()

idf_component_register(SRCS "main.c"
                            "filter.c"
                            "fsm.c"
                            "motion.c"
                            "telemetry.c"
                            "comm_uart.c"
                            "sensor_drv.c"
                            "camera_drv.c"
                            "comm_http.c"
                            "photo_upload.c"
                            "ai_prep.c"
                            "person_detect.cc"
                            "person_detect_model_data.cc"
                       INCLUDE_DIRS "."
                       EMBED_FILES "ai_samples/person.raw" "ai_samples/dog.raw"
                       PRIV_REQUIRES driver esp_timer esp_wifi esp_netif esp_event nvs_flash
                                     esp_http_client)

if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${CMAKE_CURRENT_LIST_DIR}/secrets.h")

    foreach(flag FILTER_ENABLED MEDIAN_ENABLED MEASURE_LOG_ENABLED TEST_HOOK_HANG_COMM APP_LOG_LEVEL
                 BUZZER_ACTIVE_LEVEL BG_ENABLED TTC_ENABLED AI_ENABLED
                 BG_AI_GATE BG_AI_PERSON_PCT SCAN_PERIOD_MS)
        if(DEFINED ${flag})
            target_compile_definitions(${COMPONENT_LIB} PRIVATE ${flag}=${${flag}})
        endif()
    endforeach()

    target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
endif()
