#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "app/RigStateStore.hpp"
#include "display/Canvas.hpp"
#include "display/DisplayModel.hpp"
#include "display/St7789Panel.hpp"
#include "rig/IRigCommandSink.hpp"

namespace ets {

// Reads snapshots from the store only; never talks to USB, radio or network modules.
// The BOOT button (GPIO0) cycles through the pages; a long press on the simulator fakes TX.
class DisplayController {
public:
    DisplayController(const RigStateStore& store, IRigCommandSink& rigSink) : store_(store), rigSink_(rigSink) {}
    DisplayController(const DisplayController&) = delete;
    DisplayController& operator=(const DisplayController&) = delete;

    esp_err_t start();

    static constexpr int kPageCount = 4;
    // Shows the given page (0 = MAIN) as if the button had been pressed; applied by the display task.
    void showPage(int index);
    // Calls visitor with the last rendered frame (RGB565, byte-swapped as sent to the panel) while
    // rendering is held off.
    using FrameVisitor = esp_err_t (*)(const uint16_t* frame, int width, int height, void* context);
    esp_err_t visitFrame(FrameVisitor visitor, void* context);

private:
    enum class Page : uint8_t { Main, Rig, Meters, System, Count };
    static_assert(static_cast<int>(Page::Count) == kPageCount);

    struct HeapCapsDeleter {
        void operator()(uint16_t* p) const;
    };

    static void taskEntry(void* context);
    void run();
    bool buttonChanged();
    bool handleButton(const SystemSnapshot& snapshot, uint64_t nowMs);
    void render(const SystemSnapshot& snapshot);
    void drawHeader(Canvas& canvas, const SystemSnapshot& snapshot);
    void drawMain(Canvas& canvas, const SystemSnapshot& snapshot);
    void drawRig(Canvas& canvas, const SystemSnapshot& snapshot);
    void drawMeters(Canvas& canvas, const SystemSnapshot& snapshot);
    void drawSystem(Canvas& canvas, const SystemSnapshot& snapshot);

    static constexpr uint64_t kLongPressMs = 600;

    const RigStateStore& store_;
    IRigCommandSink& rigSink_;
    St7789Panel panel_;
    std::unique_ptr<uint16_t[], HeapCapsDeleter> frame_;
    MeterAnimator meter_;
    Page page_ = Page::Main;
    bool buttonLevel_ = true;
    uint8_t buttonStable_ = 0;
    uint64_t pressedAtMs_ = 0;
    bool longPress_ = false;
    bool simulatedTx_ = false;
    bool wasTransmitting_ = false;
    bool autoMeters_ = false;
    TaskHandle_t task_ = nullptr;
    SemaphoreHandle_t frameLock_ = nullptr;
    std::atomic<int> requestedPage_{-1};
};

}  // namespace ets
