if(TT_WEB_CONSOLE)
    set(console_sources "sys/web_console.cpp" "sys/web_console_http.cpp" "sys/web_console_preview.cpp")
endif()

# On-board ES8311 + NS4150B music playback is available on lcd_1.54 only.
if(TT_BOARD STREQUAL "lcd_1.54")
    set(holo_audio_track "${CMAKE_CURRENT_SOURCE_DIR}/render/holo/Track.bin")
endif()

idf_component_register(
    SRCS
        "main.cpp"
        "app/app_frame.cpp"
        ${console_sources}
        ${TT_BSP_SOURCE}
        "core/ecosystem.cpp"
        "render/aquarium.cpp"
        "render/canvas_rgb565.cpp"
        "render/creatures.cpp"
        "render/holo/Scene.cpp"
        "render/holo/SceneArt.cpp"
        "render/holo/ArtData.cpp"
        "render/holo/ChristmasAudio.cpp"
        "render/holo/ChristmasMusic.cpp"
        "sys/net_ntp.cpp"
        "sys/provisioning.cpp"
        "sys/provisioning_api.cpp"
        "sys/provisioning_esp.cpp"
        "sys/provisioning_session.cpp"
        "sys/storage_nvs.cpp"
        "sys/usb_companion.cpp"
        "ui/network_editor.cpp"
        "ui/phone_provisioning.cpp"
        "ui/touch_menu.cpp"
    INCLUDE_DIRS "." "../include"
    PRIV_INCLUDE_DIRS ".." "bsp"
    PRIV_REQUIRES
        esp_adc
        esp_app_format
        esp_http_server
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_ledc
        esp_driver_spi
        esp_driver_usb_serial_jtag
        esp_event
        esp_hw_support
        esp_lcd
        esp_netif
        esp_timer
        esp_wifi
        lwip
        nvs_flash
)

target_compile_options(${COMPONENT_LIB} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-std=gnu++20>")
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    ${TT_BOARD_DEFINE}
    TT_BOARD_HEADER="${TT_BOARD_HEADER}"
    TT_BOARD_PROFILE=${TT_BOARD_PROFILE}
)
if(TT_BOARD STREQUAL "lcd_1.54")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TT_HOLO_AUDIO)
endif()
idf_component_get_property(qrcode_dir espressif__qrcode COMPONENT_DIR)
target_include_directories(${COMPONENT_LIB} PRIVATE "${qrcode_dir}")
idf_build_get_property(python PYTHON)
set(provision_gzip "${CMAKE_CURRENT_BINARY_DIR}/provision.html.gz")
add_custom_command(OUTPUT "${provision_gzip}"
    COMMAND "${python}" "${PROJECT_DIR}/scripts/gzip_html.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/sys/provision.html" "${provision_gzip}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sys/provision.html" "${PROJECT_DIR}/scripts/gzip_html.py"
    VERBATIM)
target_add_binary_data(${COMPONENT_LIB} "${provision_gzip}" BINARY)

if(holo_audio_track)
    target_add_binary_data(${COMPONENT_LIB} "${holo_audio_track}" BINARY)
endif()

if(TT_WEB_CONSOLE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TT_WEB_CONSOLE)
    set(console_gzip "${CMAKE_CURRENT_BINARY_DIR}/console.html.gz")
    add_custom_command(OUTPUT "${console_gzip}"
        COMMAND "${python}" "${PROJECT_DIR}/scripts/gzip_console.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/sys/console.html" "${CMAKE_CURRENT_SOURCE_DIR}/sys/console_specimens.png"
                "${console_gzip}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sys/console.html" "${CMAKE_CURRENT_SOURCE_DIR}/sys/console_specimens.png"
                "${PROJECT_DIR}/scripts/gzip_console.py" "${PROJECT_DIR}/scripts/console_page.py"
        VERBATIM)
    target_add_binary_data(${COMPONENT_LIB} "${console_gzip}" BINARY)
endif()

if(TT_STRESS)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TT_STRESS_TEST)
endif()

set_source_files_properties(
    sys/storage_nvs.cpp
    ui/network_editor.cpp
    ui/phone_provisioning.cpp
    ui/touch_menu.cpp
    PROPERTIES COMPILE_OPTIONS "-Os"
)

string(JSON source_options ERROR_VARIABLE options_error GET "${TT_BOARD_METADATA}" source_options)
if(NOT options_error)
    string(JSON option_count LENGTH "${source_options}")
    set(option_index 0)
    while(option_index LESS option_count)
        string(JSON source MEMBER "${source_options}" ${option_index})
        string(JSON option GET "${source_options}" "${source}")
        if(source STREQUAL "board.cpp")
            set(source "${TT_BSP_SOURCE}")
        endif()
        set_source_files_properties("${source}" PROPERTIES COMPILE_OPTIONS "${option}")
        math(EXPR option_index "${option_index} + 1")
    endwhile()
endif()
