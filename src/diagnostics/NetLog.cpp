#include "diagnostics/NetLog.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <lwip/sockets.h>

namespace ets {

namespace {

constexpr size_t kLineSize = 160;
constexpr UBaseType_t kQueueLength = 48;

struct Line {
    uint16_t length;
    char text[kLineSize];
};

QueueHandle_t queue = nullptr;
vprintf_like_t previous = nullptr;

int hook(const char* format, va_list args) {
    if (queue != nullptr && !xPortInIsrContext()) {
        Line line;
        va_list copy;
        va_copy(copy, args);
        const int written = std::vsnprintf(line.text, sizeof(line.text), format, copy);
        va_end(copy);
        if (written > 0) {
            line.length = static_cast<uint16_t>(written < static_cast<int>(kLineSize) ? written : kLineSize - 1);
            xQueueSend(queue, &line, 0);
        }
    }
    return previous != nullptr ? previous(format, args) : std::vprintf(format, args);
}

void sender(void*) {
    const int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    const int on = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    sockaddr_in target = {};
    target.sin_family = AF_INET;
    target.sin_port = htons(NetLog::kPort);
    target.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    Line line;
    for (;;) {
        if (xQueueReceive(queue, &line, portMAX_DELAY) == pdTRUE && fd >= 0) {
            sendto(fd, line.text, line.length, 0, reinterpret_cast<sockaddr*>(&target), sizeof(target));
        }
    }
}

}  // namespace

esp_err_t NetLog::start() {
    if (queue != nullptr) {
        return ESP_OK;
    }
    queue = xQueueCreate(kQueueLength, sizeof(Line));
    if (queue == nullptr) {
        return ESP_ERR_NO_MEM;
    }
    // Sending happens in its own task: logging from lwIP or Wi-Fi tasks must never wait on them.
    if (xTaskCreate(&sender, "netlog", 3072, nullptr, 1, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    previous = esp_log_set_vprintf(&hook);
    return ESP_OK;
}

}  // namespace ets
