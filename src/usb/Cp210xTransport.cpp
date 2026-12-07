#include "usb/Cp210xTransport.hpp"

#include <esp_log.h>
#include <sdkconfig.h>
#include <usb/vcp_cp210x.h>

namespace ets {

namespace {

constexpr const char* kTag = "cp210x";
constexpr size_t kRxBufferSize = 2048;
constexpr uint32_t kTxTimeoutMs = 50;
constexpr uint32_t kConnectTimeoutMs = 1000;
#if CONFIG_ETS_NETLOG
constexpr int kTraceChunks = 80;
#else
constexpr int kTraceChunks = 0;
#endif

}  // namespace

bool Cp210xTransport::isSupported(uint16_t vid, uint16_t pid) {
    return vid == kVendorId && (pid == CP210X_PID || pid == CP2105_PID || pid == CP2108_PID);
}

Cp210xTransport::Cp210xTransport() : rx_(xStreamBufferCreate(kRxBufferSize, 1)) {}

Cp210xTransport::~Cp210xTransport() {
    detach();
    vStreamBufferDelete(rx_);
}

bool Cp210xTransport::attach(uint16_t pid) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (handle_ != nullptr) {
        return true;
    }
    xStreamBufferReset(rx_);
    const cdc_acm_host_device_config_t config = {
        .connection_timeout_ms = kConnectTimeoutMs,
        .out_buffer_size = 64,
        .in_buffer_size = 64,
        .event_cb = &Cp210xTransport::onEvent,
        .data_cb = &Cp210xTransport::onData,
        .user_arg = this,
    };
    cdc_acm_dev_hdl_t handle = nullptr;
    const esp_err_t err = cp210x_vcp_open(pid, 0, &config, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "open failed: %s", esp_err_to_name(err));
        return false;
    }
    // IC-7300 "USB SEND"/"USB Keying" menus can map DTR/RTS to PTT/CW: keep both inactive.
    if (cdc_acm_host_set_control_line_state(handle, false, false) != ESP_OK) {
        ESP_LOGW(kTag, "DTR/RTS could not be cleared");
    }
    handle_ = handle;
    connected_ = true;
    traceBudget_ = kTraceChunks;
    ESP_LOGI(kTag, "CP210x %04X opened", pid);
    return true;
}

void Cp210xTransport::detach() {
    std::lock_guard<std::mutex> lock(mutex_);
    connected_ = false;
    if (handle_ != nullptr) {
        cdc_acm_host_close(handle_);
        handle_ = nullptr;
    }
}

bool Cp210xTransport::isOpen() const {
    return connected_;
}

size_t Cp210xTransport::write(const uint8_t* data, size_t length) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_ || handle_ == nullptr) {
        return 0;
    }
    if (traceBudget_ > 0 && traceBudget_.fetch_sub(1) > 0) {
        ESP_LOG_BUFFER_HEX_LEVEL("cp210x tx", data, length, ESP_LOG_INFO);
    }
    const esp_err_t err = cdc_acm_host_data_tx_blocking(handle_, data, length, kTxTimeoutMs);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "tx failed: %s", esp_err_to_name(err));
        return 0;
    }
    return length;
}

int Cp210xTransport::read(uint8_t* data, size_t maximum, uint32_t timeoutMs) {
    if (!connected_) {
        return -1;
    }
    return static_cast<int>(xStreamBufferReceive(rx_, data, maximum, pdMS_TO_TICKS(timeoutMs)));
}

bool Cp210xTransport::configure(const SerialConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!connected_ || handle_ == nullptr) {
        return false;
    }
    cdc_acm_line_coding_t coding = {};
    coding.dwDTERate = config.baudRate;
    coding.bDataBits = config.dataBits;
    switch (config.stopBits) {
        case SerialStopBits::One: coding.bCharFormat = 0; break;
        case SerialStopBits::OnePointFive: coding.bCharFormat = 1; break;
        case SerialStopBits::Two: coding.bCharFormat = 2; break;
    }
    switch (config.parity) {
        case SerialParity::None: coding.bParityType = 0; break;
        case SerialParity::Odd: coding.bParityType = 1; break;
        case SerialParity::Even: coding.bParityType = 2; break;
    }
    xStreamBufferReset(rx_);
    traceBudget_ = kTraceChunks;
    const esp_err_t err = cdc_acm_host_line_coding_set(handle_, &coding);
    ESP_LOGI(kTag, "line coding %u baud %u%c%u: %s", static_cast<unsigned>(coding.dwDTERate), coding.bDataBits,
             "NOE"[coding.bParityType % 3], coding.bCharFormat == 2 ? 2U : 1U, esp_err_to_name(err));
    return err == ESP_OK;
}

bool Cp210xTransport::onData(const uint8_t* data, size_t length, void* context) {
    auto* self = static_cast<Cp210xTransport*>(context);
    if (self->traceBudget_ > 0 && self->traceBudget_.fetch_sub(1) > 0) {
        ESP_LOG_BUFFER_HEX_LEVEL("cp210x rx", data, length, ESP_LOG_INFO);
    }
    if (xStreamBufferSend(self->rx_, data, length, 0) != length) {
        ESP_LOGW(kTag, "RX overflow");
    }
    return true;
}

void Cp210xTransport::onEvent(const cdc_acm_host_dev_event_data_t* event, void* context) {
    auto* self = static_cast<Cp210xTransport*>(context);
    switch (event->type) {
        case CDC_ACM_HOST_DEVICE_DISCONNECTED:
            // Handle is closed by UsbHostManager on DEV_GONE; just stop using it now.
            self->connected_ = false;
            break;
        case CDC_ACM_HOST_ERROR:
            ESP_LOGW(kTag, "CDC error %d", event->data.error);
            break;
        default:
            break;
    }
}

}  // namespace ets
