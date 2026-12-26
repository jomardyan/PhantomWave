if(CONFIG_RADAR_C3_OLED)
    set(display_sources "radar_oled.c" "oled_screen.c")
elseif(CONFIG_RADAR_TTGO_DISPLAY)
    set(display_sources "ttgo_panel.c" "ttgo_screen.c" "radar_ttgo.c")
endif()

# IDF resolves component dependencies before loading project Kconfig options.
if(IDF_TARGET STREQUAL "esp32")
    set(display_deps esp_lcd esp_driver_spi)
endif()
if(DEFINED ENV{RADAR_HOMEKIT_PATH})
    set(homekit_deps esp_hap_core esp_hap_apple_profiles)
    set(homekit_sources "radar_homekit.c" "home_events.c" "home_settings.c" "home_metrics.c")
endif()

idf_component_register(
    SRCS "main.c" "radar_server.c" "detector.c" "radar_mqtt.c" "provision.c"
         "portal.c" "portal_http.c" "portal_dns.c" "pattern.c" "activity_log.c" "radar_led.c"
         "lab.c" "signatures.c" "device_info.c" "cpu_meter.c" "system_monitor.c" "csi_format.c"
         "sensors.c" "sensor_config.c" "sensor_drivers.c" "sensor_decode.c" ${display_sources} ${homekit_sources}
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_uart esp_driver_gpio esp_event esp_http_server esp_netif esp_timer
                  esp_wifi esp_hw_support esp_driver_rmt esp_app_format json lwip mqtt nvs_flash
                  app_update bootloader_support spi_flash esp_driver_tsens esp_partition
                  esp_driver_i2c esp_adc ${display_deps} ${homekit_deps}
    EMBED_FILES "dashboard.html.gz"
)
if(DEFINED ENV{RADAR_HOMEKIT_PATH})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE RADAR_HOMEKIT=1)
endif()
