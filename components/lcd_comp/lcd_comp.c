#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_ili9488.h"
#include "esp_lcd_touch_xpt2046.h"
#include "lvgl.h"


#include "minhaFonete_24px.h"
#include "lcd_comp.h"

static const char *TAG = "DISPLAY";

#define LCD_H_RES      480
#define LCD_V_RES      320
#define LCD_SPI_CLK_HZ (20 * 1000 * 1000)

#define PIN_NUM_MOSI        23
#define PIN_NUM_SCLK        18
#define PIN_NUM_DC          27
#define PIN_NUM_RST         14
#define PIN_NUM_BK_LIGHT    15
#define PIN_NUM_DISPLAY_CS  12
#define PIN_NUM_TOUCH_CS    12
#define PIN_NUM_TOUCH_IRQ   25

#define LVGL_TICK_PERIOD_MS 2

lv_obj_t *mem_label_global = NULL;

static bool notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t panel_io, esp_lcd_panel_io_event_data_t *edata, void *user_ctx) {
    lv_disp_drv_t *disp_driver = (lv_disp_drv_t *)user_ctx;
    lv_disp_flush_ready(disp_driver);
    return false;
}

static void liberar_cbuf_event_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        void *cbuf = lv_event_get_user_data(e);
        if (cbuf) {
            free(cbuf);  // Libera o buffer da canvas
        }
    }
}

void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map) {
    esp_lcd_panel_handle_t panel_handle = (esp_lcd_panel_handle_t)drv->user_data;
    esp_lcd_panel_draw_bitmap(panel_handle, area->x1, area->y1, area->x2 + 1, area->y2 + 1, color_map);
}

void lvgl_tick_cb(void *arg) {
    lv_tick_inc(LVGL_TICK_PERIOD_MS);
}

void lvgl_touch_read_cb(lv_indev_drv_t *indev_drv, lv_indev_data_t *data) {
    esp_lcd_touch_handle_t touch_handle = (esp_lcd_touch_handle_t)indev_drv->user_data;
    // Lê os dados do hardware e armazena em um buffer na SRAM
    esp_lcd_touch_read_data(touch_handle);

    // Recupera as coordenadas já lidas e processadas
    uint16_t x[1];
    uint16_t y[1];
    uint16_t strength[1];
    uint8_t count = 0;
    // Pega as coordenadas do buffer interno. O retorno booleano indica se está pressionado
    bool touchpad_pressed = esp_lcd_touch_get_coordinates(touch_handle, x, y, strength, &count, 1);

    if (touchpad_pressed && count > 0) {
        data->point.x = x[0];
        data->point.y = y[0];
        data->state = LV_INDEV_STATE_PR; // Pressionado
        printf("Touch at x=%d, y=%d\n", x[0], y[0]); // Debug
    } else {
        data->state = LV_INDEV_STATE_REL; // Solto
    }
}

void btn_event_cb(lv_event_t *e) {
    lv_obj_t *btn_label = (lv_obj_t *) lv_event_get_user_data(e);
    lv_label_set_text(btn_label, "OK");
}

void update_mem_cb(lv_timer_t *timer) {
    char mem_str[64];
    size_t free_mem = heap_caps_get_free_size(MALLOC_CAP_DEFAULT);
    snprintf(mem_str, sizeof(mem_str), "Memória livre: %u bytes", (unsigned int)free_mem);
    lv_label_set_text(mem_label_global, mem_str);
}

// FUNÇÕES DE APLICAÇÃO

// Inicialização do display e touch juntos
bool inicializa_LCD_ili9488() {

    // INICIALIZAÇÃO DO TOUCH
    esp_lcd_touch_handle_t tp = NULL;
    esp_lcd_panel_io_handle_t tp_io_handle = NULL;
    esp_lcd_panel_io_spi_config_t tp_io_config = ESP_LCD_TOUCH_IO_SPI_XPT2046_CONFIG(PIN_NUM_TOUCH_CS);
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &tp_io_config, &tp_io_handle));

    esp_lcd_touch_config_t tp_cfg = {
        .x_max = LCD_H_RES,
        .y_max = LCD_V_RES,
        .rst_gpio_num = -1,
        .int_gpio_num = PIN_NUM_TOUCH_IRQ,
        .flags = {
            .swap_xy = 0,
            .mirror_x = 0,
            .mirror_y = 0,
        },
    };

    ESP_LOGI(TAG, "Inicizado controlador do touch");
    ESP_ERROR_CHECK(esp_lcd_touch_new_spi_xpt2046(tp_io_handle, &tp_cfg, &tp));

    // INICIALIZAÇÃO DA TELA
    static lv_disp_draw_buf_t draw_buf;
    static lv_disp_drv_t disp_drv;

    gpio_config_t bk_gpio_config = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << PIN_NUM_BK_LIGHT
    };
    gpio_config(&bk_gpio_config);
    gpio_set_level(PIN_NUM_BK_LIGHT, 0);

    spi_bus_config_t buscfg = {
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_NUM_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_H_RES * LCD_V_RES * sizeof(uint16_t)
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));

    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = PIN_NUM_CS,
        .dc_gpio_num = PIN_NUM_DC,
        .spi_mode = 0,
        .pclk_hz = LCD_SPI_CLK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = notify_lvgl_flush_ready,
        .user_ctx = &disp_drv,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_config, &io_handle));

    esp_lcd_panel_handle_t panel_handle = NULL;
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = PIN_NUM_RST,
        .color_space = ESP_LCD_COLOR_SPACE_RGB,
        .bits_per_pixel = 18,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_ili9488(io_handle, &panel_config, LCD_H_RES * 20 * sizeof(lv_color_t), &panel_handle));

    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    vTaskDelay(pdMS_TO_TICKS(100)); // Delay extra

    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(panel_handle, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_handle, true, false));

    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel_handle, false));

    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(panel_handle, 0, 0));
    gpio_set_level(PIN_NUM_BK_LIGHT, 1);

    lv_init();
    lv_color_t *buf1 = heap_caps_malloc(LCD_H_RES * 20 * sizeof(lv_color_t), MALLOC_CAP_DMA);
    lv_color_t *buf2 = heap_caps_malloc(LCD_H_RES * 20 * sizeof(lv_color_t), MALLOC_CAP_DMA);
    assert(buf1 && buf2);
    lv_disp_draw_buf_init(&draw_buf, buf1, buf2, LCD_H_RES * 20);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = LCD_H_RES;
    disp_drv.ver_res = LCD_V_RES;
    disp_drv.flush_cb = lvgl_flush_cb;
    disp_drv.draw_buf = &draw_buf;
    disp_drv.user_data = panel_handle;
    disp_drv.full_refresh = true;
    lv_disp_t *disp = lv_disp_drv_register(&disp_drv);

    // Registra o touch como entrada na LVGL
    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.disp = disp;
    indev_drv.read_cb = lvgl_touch_read_cb; // Associa a função de leitura
    indev_drv.user_data = tp;               // Passa o handle do touch para o callback
    lv_indev_drv_register(&indev_drv);

    const esp_timer_create_args_t tick_args = {
        .callback = &lvgl_tick_cb,
        .name = "lvgl_tick"
    };
    esp_timer_handle_t tick_timer;
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(tick_timer, LVGL_TICK_PERIOD_MS * 1000));

    return true;
}

// Escreve char[] no meio da tela
void criar_texto(const char *texto, lv_coord_t x, lv_coord_t y) {
    lv_obj_clean(lv_scr_act());
    lv_obj_t *label = lv_label_create(lv_scr_act());
    lv_label_set_text(label, texto);
    lv_obj_align(label, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_text_font(label, &minhaFonte_24px, LV_PART_MAIN);
}