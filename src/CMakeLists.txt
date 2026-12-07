file(GLOB_RECURSE app_sources ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)

idf_component_register(
    SRCS ${app_sources}
    INCLUDE_DIRS "."
    REQUIRES
        driver
        esp_adc
        esp_driver_usb_serial_jtag
        esp_event
        esp_http_server
        esp_lcd
        esp_netif
        esp_timer
        esp_wifi
        nvs_flash
        usb
)
