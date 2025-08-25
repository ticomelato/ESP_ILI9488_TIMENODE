idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES lcd_comp esp_lcd_ili9488 esp_lcd_touch_xpt2046 lvgl)