idf_component_register(
    SRCS "main.c" "radar_server.c" "detector.c" "radar_mqtt.c" "provision.c"
         "portal.c" "portal_http.c" "portal_dns.c" "pattern.c" "activity_log.c" "radar_led.c"
         "lab.c" "signatures.c" "device_info.c" "cpu_meter.c" "system_monitor.c" "csi_format.c"
         "sensors.c" "sensor_config.c" "sensor_drivers.c" "sensor_decode.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_uart esp_driver_gpio esp_event esp_http_server esp_netif esp_timer
                  esp_wifi esp_hw_support esp_driver_rmt esp_app_format json lwip mqtt nvs_flash
                  app_update bootloader_support spi_flash esp_driver_tsens esp_partition
                  esp_driver_i2c esp_adc
    EMBED_FILES "dashboard.html.gz"
)
