idf_component_register(
    SRCS "main.c" "radar_server.c" "detector.c" "radar_mqtt.c" "provision.c"
         "portal.c" "portal_http.c" "portal_dns.c" "pattern.c" "activity_log.c" "radar_led.c"
         "lab.c" "signatures.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_uart esp_driver_gpio esp_event esp_http_server esp_netif esp_timer
                  esp_wifi esp_hw_support esp_driver_rmt esp_app_format json lwip mqtt nvs_flash
    EMBED_FILES "dashboard.html.gz"
)
