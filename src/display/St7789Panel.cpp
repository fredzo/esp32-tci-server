#include "display/St7789Panel.hpp"

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>

#include "display/TDisplayS3Pins.hpp"

namespace ets {

namespace {

constexpr const char* kTag = "st7789";
constexpr TickType_t kTransferTimeout = pdMS_TO_TICKS(1000);

struct PanelInitCommand {
    uint8_t command;
    uint8_t data[14];
    uint8_t length;
    bool delayAfter;
};

// ST7789V init table from LILYGO lv_demos.ino (LCD_MODULE_CMD_1), required by newer
// T-Display-S3 panel revisions. See THIRD_PARTY_NOTICES.
constexpr PanelInitCommand kVendorInit[] = {
    {0x11, {0}, 0, true},
    {0x3A, {0x05}, 1, false},
    {0xB2, {0x0B, 0x0B, 0x00, 0x33, 0x33}, 5, false},
    {0xB7, {0x75}, 1, false},
    {0xBB, {0x28}, 1, false},
    {0xC0, {0x2C}, 1, false},
    {0xC2, {0x01}, 1, false},
    {0xC3, {0x1F}, 1, false},
    {0xC6, {0x13}, 1, false},
    {0xD0, {0xA7}, 1, false},
    {0xD0, {0xA4, 0xA1}, 2, false},
    {0xD6, {0xA1}, 1, false},
    {0xE0, {0xF0, 0x05, 0x0A, 0x06, 0x06, 0x03, 0x2B, 0x32, 0x43, 0x36, 0x11, 0x10, 0x2B, 0x32}, 14, false},
    {0xE1, {0xF0, 0x08, 0x0C, 0x0B, 0x09, 0x24, 0x2B, 0x22, 0x43, 0x38, 0x15, 0x16, 0x2F, 0x37}, 14, false},
};

esp_err_t configureOutput(int pin, int level) {
    gpio_config_t config = {};
    config.pin_bit_mask = 1ULL << pin;
    config.mode = GPIO_MODE_OUTPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&config), kTag, "gpio_config %d", pin);
    return gpio_set_level(static_cast<gpio_num_t>(pin), level);
}

}  // namespace

St7789Panel::~St7789Panel() {
    release();
}

void St7789Panel::release() {
    if (panel_ != nullptr) {
        esp_lcd_panel_del(panel_);
        panel_ = nullptr;
    }
    if (io_ != nullptr) {
        esp_lcd_panel_io_del(io_);
        io_ = nullptr;
    }
    if (bus_ != nullptr) {
        esp_lcd_del_i80_bus(bus_);
        bus_ = nullptr;
    }
    if (transferDone_ != nullptr) {
        vSemaphoreDelete(transferDone_);
        transferDone_ = nullptr;
    }
}

esp_err_t St7789Panel::init(size_t maxTransferBytes) {
    using namespace tdisplays3;

    transferDone_ = xSemaphoreCreateBinaryStatic(&transferDoneStorage_);

    ESP_RETURN_ON_ERROR(configureOutput(kPinPowerOn, 1), kTag, "power pin");
    ESP_RETURN_ON_ERROR(configureOutput(kPinLcdRd, 1), kTag, "RD pin");
    ESP_RETURN_ON_ERROR(configureOutput(kPinLcdBacklight, 0), kTag, "backlight pin");

    esp_lcd_i80_bus_config_t busConfig = {};
    busConfig.dc_gpio_num = kPinLcdDc;
    busConfig.wr_gpio_num = kPinLcdWr;
    busConfig.clk_src = LCD_CLK_SRC_DEFAULT;
    const int dataPins[8] = {kPinLcdD0, kPinLcdD1, kPinLcdD2, kPinLcdD3,
                             kPinLcdD4, kPinLcdD5, kPinLcdD6, kPinLcdD7};
    for (int i = 0; i < 8; ++i) {
        busConfig.data_gpio_nums[i] = dataPins[i];
    }
    busConfig.bus_width = 8;
    busConfig.max_transfer_bytes = maxTransferBytes;
    ESP_RETURN_ON_ERROR(esp_lcd_new_i80_bus(&busConfig, &bus_), kTag, "i80 bus");

    esp_lcd_panel_io_i80_config_t ioConfig = {};
    ioConfig.cs_gpio_num = kPinLcdCs;
    ioConfig.pclk_hz = kLcdPixelClockHz;
    ioConfig.trans_queue_depth = 10;
    ioConfig.on_color_trans_done = &St7789Panel::onTransferDone;
    ioConfig.user_ctx = this;
    ioConfig.lcd_cmd_bits = 8;
    ioConfig.lcd_param_bits = 8;
    ioConfig.dc_levels.dc_idle_level = 0;
    ioConfig.dc_levels.dc_cmd_level = 0;
    ioConfig.dc_levels.dc_dummy_level = 0;
    ioConfig.dc_levels.dc_data_level = 1;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i80(bus_, &ioConfig, &io_), kTag, "panel io");

    esp_lcd_panel_dev_config_t panelConfig = {};
    panelConfig.reset_gpio_num = kPinLcdReset;
    panelConfig.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panelConfig.bits_per_pixel = 16;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io_, &panelConfig, &panel_), kTag, "st7789");

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel_), kTag, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel_), kTag, "init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel_, true), kTag, "invert");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_swap_xy(panel_, true), kTag, "swap_xy");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(panel_, false, true), kTag, "mirror");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_set_gap(panel_, kLcdGapX, kLcdGapY), kTag, "gap");

    for (const PanelInitCommand& step : kVendorInit) {
        ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io_, step.command,
                                                      step.length > 0 ? step.data : nullptr,
                                                      step.length),
                            kTag, "vendor cmd 0x%02X", step.command);
        if (step.delayAfter) {
            vTaskDelay(pdMS_TO_TICKS(120));
        }
    }

    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(panel_, true), kTag, "display on");
    ESP_LOGI(kTag, "panel ready %dx%d", width(), height());
    return ESP_OK;
}

bool St7789Panel::onTransferDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*,
                                 void* context) {
    auto* self = static_cast<St7789Panel*>(context);
    BaseType_t higherPriorityWoken = pdFALSE;
    xSemaphoreGiveFromISR(self->transferDone_, &higherPriorityWoken);
    return higherPriorityWoken == pdTRUE;
}

esp_err_t St7789Panel::drawBitmap(int x0, int y0, int x1, int y1, const uint16_t* pixels) {
    if (panel_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    ESP_RETURN_ON_ERROR(esp_lcd_panel_draw_bitmap(panel_, x0, y0, x1, y1, pixels), kTag, "draw");
    if (xSemaphoreTake(transferDone_, kTransferTimeout) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

void St7789Panel::setBacklight(bool on) {
    gpio_set_level(static_cast<gpio_num_t>(tdisplays3::kPinLcdBacklight), on ? 1 : 0);
}

int St7789Panel::width() const {
    return tdisplays3::kLcdHorizontalRes;
}

int St7789Panel::height() const {
    return tdisplays3::kLcdVerticalRes;
}

}  // namespace ets
