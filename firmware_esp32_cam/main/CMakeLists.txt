# secrets.h is not committed (D08). Stop early with a clear message if it is missing.
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/secrets.h")
    message(FATAL_ERROR "Chép main/secrets.example.h thành main/secrets.h và điền giá trị")
endif()

idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS ".")

# Make CMake re-run (and so re-check the block above) whenever secrets.h changes or
# disappears, so a plain `idf.py build` on an existing build dir also prints the message
# instead of a bare "No such file" from the compiler. Skipped during ESP-IDF's early
# requirements expansion, where CMake runs in script mode.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${CMAKE_CURRENT_LIST_DIR}/secrets.h")
endif()
