#include "diagnostics/Diagnostics.hpp"

#include <esp_chip_info.h>
#include <esp_heap_caps.h>
#include <esp_idf_version.h>
#include <esp_log.h>

#include "app/Version.hpp"

namespace ets {

void logBootBanner() {
    esp_chip_info_t chip = {};
    esp_chip_info(&chip);
    ESP_LOGI("diag", "%s v%s (ESP-IDF %s), %d cores, rev %d, free heap %u", kProjectName,
             kFirmwareVersion, esp_get_idf_version(), chip.cores, chip.revision,
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DEFAULT)));
}

}  // namespace ets
