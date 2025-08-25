#ifndef LCD_COMP_H
#define LCD_COMP_H

#include "lvgl.h"
#include <stdbool.h>

// Definições de resolução e pinos
#define LCD_H_RES      480
#define LCD_V_RES      320
#define LCD_SPI_CLK_HZ (20 * 1000 * 1000)

#define PIN_NUM_MOSI     9
#define PIN_NUM_SCLK     46
#define PIN_NUM_CS       12
#define PIN_NUM_DC       10
#define PIN_NUM_RST      11
#define PIN_NUM_BK_LIGHT 15

#define LVGL_TICK_PERIOD_MS 2
extern lv_obj_t *mem_label_global;

// Funções públicas disponíveis no módulo
bool inicializa_LCD_ili9488(void);
void criar_texto(const char *texto, lv_coord_t x , lv_coord_t y);
void criar_neve(void);
void btn_event_cb(lv_event_t *e);
// Para atualizar a memória livre em um label (caso deseje usar de fora)
void update_mem_cb(lv_timer_t *timer);

#endif // LCD_COMP_H
