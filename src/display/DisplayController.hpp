#pragma once

#include <cstdint>
#include <memory>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "app/RigStateStore.hpp"
#include "display/DisplayModel.hpp"
#include "display/St7789Panel.hpp"

namespace ets {

// Reads snapshots from the store only; never talks to USB, radio or network modules.
class DisplayController {
public:
    explicit DisplayController(const RigStateStore& store) : store_(store) {}
    DisplayController(const DisplayController&) = delete;
    DisplayController& operator=(const DisplayController&) = delete;

    esp_err_t start();

private:
    struct HeapCapsDeleter {
        void operator()(uint16_t* p) const;
    };

    static void taskEntry(void* context);
    void run();
    void render(const StatusPage& page, bool force);
    void renderLine(const StatusLine& line, StatusLine& shown, int y, int scale, uint16_t color, bool force);
    esp_err_t drawLine(int y, const char* text, int scale, uint16_t color);
    esp_err_t drawSMeterBar(int filledPx);
    esp_err_t drawSMeterScale();
    esp_err_t clear();

    const RigStateStore& store_;
    St7789Panel panel_;
    std::unique_ptr<uint16_t[], HeapCapsDeleter> band_;
    StatusPage shown_{};
    int shownBarPx_ = -1;
    TaskHandle_t task_ = nullptr;
};

}  // namespace ets
