#include "display/ScreenshotEndpoint.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace ets {

namespace {

// Long enough for the display task (20 ms loop) to render a requested page.
constexpr TickType_t kPageSettle = pdMS_TO_TICKS(150);
constexpr int kRowsPerChunk = 8;

void put16(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}

void put32(uint8_t* p, uint32_t v) {
    put16(p, v);
    put16(p + 2, v >> 16);
}

esp_err_t sendBmp(const uint16_t* frame, int width, int height, void* context) {
    auto* request = static_cast<httpd_req_t*>(context);
    const uint32_t rowBytes = static_cast<uint32_t>(width) * 2;  // multiple of 4 for even widths
    constexpr uint32_t kHeaderBytes = 14 + 40 + 12;

    // BITMAPFILEHEADER + BITMAPINFOHEADER with RGB565 BI_BITFIELDS masks, top-down rows.
    uint8_t header[kHeaderBytes] = {'B', 'M'};
    put32(header + 2, kHeaderBytes + rowBytes * height);
    put32(header + 10, kHeaderBytes);
    put32(header + 14, 40);
    put32(header + 18, width);
    put32(header + 22, static_cast<uint32_t>(-height));
    put16(header + 26, 1);
    put16(header + 28, 16);
    put32(header + 30, 3);
    put32(header + 34, rowBytes * height);
    put32(header + 54, 0xF800);
    put32(header + 58, 0x07E0);
    put32(header + 62, 0x001F);
    esp_err_t err = httpd_resp_send_chunk(request, reinterpret_cast<const char*>(header), sizeof(header));

    // The framebuffer holds big-endian pixels for the panel; BMP wants little-endian.
    // Static: the httpd task stack is small and requests are served one at a time.
    static uint8_t rows[kRowsPerChunk * 320 * 2];
    const int rowsPerChunk = static_cast<int>(sizeof(rows) / rowBytes);
    for (int y = 0; y < height && err == ESP_OK; y += rowsPerChunk) {
        const int count = std::min(rowsPerChunk, height - y);
        const uint16_t* src = frame + static_cast<size_t>(y) * width;
        for (int i = 0; i < count * width; ++i) {
            rows[i * 2] = static_cast<uint8_t>(src[i] >> 8);
            rows[i * 2 + 1] = static_cast<uint8_t>(src[i]);
        }
        err = httpd_resp_send_chunk(request, reinterpret_cast<const char*>(rows), count * rowBytes);
    }
    return err;
}

esp_err_t onScreenshot(httpd_req_t* request) {
    auto* display = static_cast<DisplayController*>(request->user_ctx);
    char query[16];
    char value[4];
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) == ESP_OK &&
        httpd_query_key_value(query, "page", value, sizeof(value)) == ESP_OK) {
        const int page = std::atoi(value);
        if (page < 0 || page >= DisplayController::kPageCount) {
            return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "page must be 0..3");
        }
        display->showPage(page);
        vTaskDelay(kPageSettle);
    }
    httpd_resp_set_type(request, "image/bmp");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    if (display->visitFrame(&sendBmp, request) != ESP_OK) {
        return ESP_FAIL;
    }
    return httpd_resp_send_chunk(request, nullptr, 0);
}

}  // namespace

esp_err_t registerScreenshotEndpoint(httpd_handle_t server, DisplayController& display) {
    if (server == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    httpd_uri_t uri = {};
    uri.uri = "/screenshot";
    uri.method = HTTP_GET;
    uri.handler = &onScreenshot;
    uri.user_ctx = &display;
    return httpd_register_uri_handler(server, &uri);
}

}  // namespace ets
