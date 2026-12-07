#pragma once

#include <esp_err.h>
#include <esp_http_server.h>

#include "display/DisplayController.hpp"

namespace ets {

// GET /screenshot[?page=0..3] returns the current screen as a 16-bit BMP.
// The optional page (0 = MAIN, 1 = RIG, 2 = TX METERS, 3 = SYSTEM) is shown before the capture.
esp_err_t registerScreenshotEndpoint(httpd_handle_t server, DisplayController& display);

}  // namespace ets
