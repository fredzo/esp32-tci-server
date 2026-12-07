#pragma once

#include <cstddef>
#include <cstdint>

#include <esp_err.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_types.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace ets {

// RAII owner of the T-Display-S3 ST7789 panel on the ESP32-S3 i80 8-bit bus.
class St7789Panel {
public:
    St7789Panel() = default;
    ~St7789Panel();
    St7789Panel(const St7789Panel&) = delete;
    St7789Panel& operator=(const St7789Panel&) = delete;

    esp_err_t init(size_t maxTransferBytes);
    // Blocks until the DMA transfer of `pixels` is complete, so the buffer can be reused.
    esp_err_t drawBitmap(int x0, int y0, int x1, int y1, const uint16_t* pixels);
    void setBacklight(bool on);

    int width() const;
    int height() const;

private:
    static bool onTransferDone(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t* event,
                               void* context);
    void release();

    esp_lcd_i80_bus_handle_t bus_ = nullptr;
    esp_lcd_panel_io_handle_t io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    SemaphoreHandle_t transferDone_ = nullptr;
    StaticSemaphore_t transferDoneStorage_{};
};

}  // namespace ets
