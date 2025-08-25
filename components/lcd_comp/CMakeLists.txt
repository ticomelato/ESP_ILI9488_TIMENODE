idf_component_register(
    SRCS "lcd_comp.c"
    INCLUDE_DIRS "."
    REQUIRES lvgl esp_timer esp_lcd esp_lcd_ili9488 esp_lcd_touch_xpt2046 log driver font 
)