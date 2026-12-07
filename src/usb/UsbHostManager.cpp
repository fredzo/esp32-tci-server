#include "usb/UsbHostManager.hpp"

#include <driver/usb_serial_jtag.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <usb/cdc_acm_host.h>

namespace ets {

namespace {

constexpr const char* kTag = "usb";
// The SOF monitor needs a few ticks after boot before reporting "no host".
constexpr TickType_t kPcDetectDelay = pdMS_TO_TICKS(300);

}  // namespace

const char* toString(UsbMode mode) {
    switch (mode) {
        case UsbMode::Unknown: return "-";
        case UsbMode::Device: return "PC";
        case UsbMode::Host: return "HOST";
    }
    return "invalid";
}

esp_err_t UsbHostManager::start(IUsbHostListener& listener) {
    listener_ = &listener;
    vTaskDelay(kPcDetectDelay);
    if (usb_serial_jtag_is_connected()) {
        mode_ = UsbMode::Device;
        ESP_LOGI(kTag, "PC detected on USB: console kept, radio port disabled");
        return ESP_OK;
    }

    ESP_LOGW(kTag, "no PC detected: switching USB to host mode, console output stops here");
    usb_host_config_t hostConfig = {};
    hostConfig.intr_flags = ESP_INTR_FLAG_LOWMED;
    esp_err_t err = usb_host_install(&hostConfig);
    if (err != ESP_OK) {
        return err;
    }
    if (xTaskCreate(&UsbHostManager::libraryTaskEntry, "usb_lib", 4096, this, 10, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    cdc_acm_host_driver_config_t cdcConfig = {};
    cdcConfig.driver_task_stack_size = 4096;
    cdcConfig.driver_task_priority = 10;
    cdcConfig.xCoreID = 0;
    err = cdc_acm_host_install(&cdcConfig);
    if (err != ESP_OK) {
        return err;
    }
    usb_host_client_config_t clientConfig = {};
    clientConfig.is_synchronous = false;
    clientConfig.max_num_event_msg = 5;
    clientConfig.async.client_event_callback = &UsbHostManager::onClientEvent;
    clientConfig.async.callback_arg = this;
    err = usb_host_client_register(&clientConfig, &client_);
    if (err != ESP_OK) {
        return err;
    }
    if (xTaskCreate(&UsbHostManager::clientTaskEntry, "usb_client", 4096, this, 6, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    mode_ = UsbMode::Host;
    return ESP_OK;
}

void UsbHostManager::libraryTaskEntry(void* context) {
    (void)context;
    for (;;) {
        uint32_t flags = 0;
        usb_host_lib_handle_events(portMAX_DELAY, &flags);
    }
}

void UsbHostManager::clientTaskEntry(void* context) {
    static_cast<UsbHostManager*>(context)->runClient();
}

void UsbHostManager::onClientEvent(const usb_host_client_event_msg_t* message, void* context) {
    // Runs inside usb_host_client_handle_events(); the work is done right after it returns.
    auto* self = static_cast<UsbHostManager*>(context);
    if (message->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
        if (self->pendingCount_ < kMaxPending) {
            self->pendingAddresses_[self->pendingCount_++] = message->new_dev.address;
        }
    } else if (message->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
        self->pendingGone_ = message->dev_gone.dev_hdl;
    }
}

void UsbHostManager::runClient() {
    for (;;) {
        usb_host_client_handle_events(client_, pdMS_TO_TICKS(100));
        if (pendingGone_ != nullptr) {
            const usb_device_handle_t gone = pendingGone_;
            pendingGone_ = nullptr;
            handleDeviceGone(gone);
        }
        for (size_t i = 0; i < pendingCount_; ++i) {
            handleNewDevice(pendingAddresses_[i]);
        }
        pendingCount_ = 0;
    }
}

void UsbHostManager::handleNewDevice(uint8_t address) {
    usb_device_handle_t device = nullptr;
    if (usb_host_device_open(client_, address, &device) != ESP_OK) {
        ESP_LOGW(kTag, "device %u could not be opened", address);
        return;
    }
    const usb_device_desc_t* descriptor = nullptr;
    if (usb_host_get_device_descriptor(device, &descriptor) != ESP_OK || descriptor == nullptr) {
        ESP_LOGW(kTag, "device %u: no descriptor", address);
        usb_host_device_close(client_, device);
        return;
    }
    const uint16_t vid = descriptor->idVendor;
    const uint16_t pid = descriptor->idProduct;
    // Hubs, audio codecs and a second serial bridge are not ours: release them silently.
    if (device_ != nullptr || !Cp210xTransport::isSupported(vid, pid)) {
        ESP_LOGI(kTag, "device %u %04X:%04X (class %02X) ignored", address, vid, pid,
                 descriptor->bDeviceClass);
        usb_host_device_close(client_, device);
        return;
    }
    device_ = device;
    vid_ = vid;
    pid_ = pid;
    ESP_LOGI(kTag, "serial bridge %04X:%04X attached at address %u", vid, pid, address);
    listener_->onUsbHostEvent(UsbHostEvent::DeviceAttached);
    if (transport_.attach(pid)) {
        listener_->onUsbHostEvent(UsbHostEvent::Enumerated);
    } else {
        listener_->onUsbHostEvent(UsbHostEvent::EnumerationFailed);
    }
}

void UsbHostManager::handleDeviceGone(usb_device_handle_t device) {
    if (device != device_) {
        return;
    }
    transport_.detach();
    usb_host_device_close(client_, device_);
    device_ = nullptr;
    vid_ = 0;
    pid_ = 0;
    ESP_LOGI(kTag, "serial bridge detached");
    listener_->onUsbHostEvent(UsbHostEvent::DeviceDetached);
}
}  // namespace ets
