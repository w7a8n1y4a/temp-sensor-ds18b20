idf_component_register(
    SRCS "app_main.c" "provision.c" "../common/ds18b20.c"
    INCLUDE_DIRS "." "../common"
    REQUIRES pepeunit_esp_idf_client esp_driver_gpio esp_rom esp_timer
             app_update esp_partition nvs_flash
)
