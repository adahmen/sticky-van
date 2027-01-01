idf_component_register(
    SRCS "main.cpp" "hw/board.cpp" "hw/sticky_display.cpp" "hw/sticky_sht40.cpp"
         "hw/sticky_charger.cpp" "hw/touch.cpp" "hw/buttons.cpp" "hw/rtc.cpp"
         "hw/console.cpp" "hw/ble.cpp" "hw/gatt.cpp" "hw/storage.cpp" "hw/power.cpp" "hw/battery.cpp"
         "hw/sleep_mode.cpp" "hw/history_flash.cpp" "hw/portal.cpp"
    INCLUDE_DIRS "hw"
    REQUIRES core seeed_epaper gt911 button bt nvs_flash console esp_psram
             esp_app_format esp_driver_gpio esp_driver_i2c esp_driver_spi esp_driver_uart esp_hw_support esp_timer
             esp_partition esp_wifi esp_netif esp_event esp_http_server lwip
)
