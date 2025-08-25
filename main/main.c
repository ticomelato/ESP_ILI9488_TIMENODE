#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_sntp.h"

#include "lcd_comp.h"
#include "lvgl.h"

void app_main(void)
{
    inicializa_LCD_ili9488();

    while (1)
    {
        criar_texto("TEXTO DE TESTE HAHAHAHAHAHAHAAAH",0,0);
        vTaskDelay(pdMS_TO_TICKS(10));
        lv_timer_handler();
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}