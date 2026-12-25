idf_component_register(
    SRCS "bimmer_esp32.c" "iap2.c" "web_status.c"
    INCLUDE_DIRS "."
    REQUIRES bt nvs_flash esp_wifi esp_netif esp_event esp_http_server
)
