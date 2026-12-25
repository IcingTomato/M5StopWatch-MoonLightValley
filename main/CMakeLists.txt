set(EXTRA_DEFS "")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated_assets.h")
    list(APPEND EXTRA_DEFS -DHAS_MOONLIGHT_ASSETS)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated_sprites.h")
    list(APPEND EXTRA_DEFS -DHAS_CUSTOM_SPRITES)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/local_secrets.h")
    list(APPEND EXTRA_DEFS -DHAS_LOCAL_SECRETS)
endif()

idf_component_register(
    SRCS
        "main.cpp"
        "co5300_raw.cpp"
        "hud_font.cpp"
        "farm_world.cpp"
        "sprites.cpp"
        "ai_agent.cpp"
        "audio_sfx.cpp"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_spi
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_gpio
        esp_driver_usb_serial_jtag
        esp_timer
        nvs_flash
        esp_wifi
        esp_event
        esp_netif
        esp_http_client
        mbedtls
        json
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3 -fno-exceptions -fno-rtti ${EXTRA_DEFS})
