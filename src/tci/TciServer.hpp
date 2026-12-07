#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include <esp_err.h>
#include <esp_http_server.h>
#include <esp_timer.h>

#include "app/RigStateStore.hpp"
#include "rig/IRigCommandSink.hpp"
#include "tci/TciSession.hpp"
#include "tci/TciTypes.hpp"

namespace ets {

class ITciSessionListener {
public:
    virtual ~ITciSessionListener() = default;
    virtual void onTciStatusChanged(TciServerStatus status, uint8_t clients) = 0;
    // Must trigger a fail-safe RX request if the client was controlling TX.
    virtual void onTciClientDisconnected() = 0;
    virtual void onTciProtocolError() = 0;
};

// WebSocket transport for TciSession. All session access happens in the httpd task.
class TciServer {
public:
    TciServer(const RigStateStore& store, IRigCommandSink& sink) : store_(store), sink_(sink) {}
    ~TciServer();
    TciServer(const TciServer&) = delete;
    TciServer& operator=(const TciServer&) = delete;

    esp_err_t start(uint16_t port, ITciSessionListener& listener);
    void stop();
    bool isRunning() const { return server_ != nullptr; }
    // Shared with other HTTP endpoints (screenshot).
    httpd_handle_t httpServer() const { return server_; }

private:
    static constexpr size_t kMaxFrameLength = 512;
    static constexpr size_t kMaxClients = 4;
    // TCI 2.1 servers notify state changes on a 30 ms tick.
    static constexpr uint64_t kTickPeriodUs = 30 * 1000;

    struct Client {
        int fd = -1;
        TciSession session;
    };

    static esp_err_t onWebSocket(httpd_req_t* request);
    static esp_err_t onSocketOpened(httpd_handle_t server, int socket);
    static void onSocketClosed(httpd_handle_t server, int socket);
    static void onTimer(void* context);
    static void onTickWork(void* context);
    static void noFree(void*) {}
    Client* findClient(int fd);
    uint8_t clientCount() const;
    void publishStatus();

    const RigStateStore& store_;
    IRigCommandSink& sink_;
    httpd_handle_t server_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    std::atomic<bool> tickPending_{false};
    ITciSessionListener* listener_ = nullptr;
    std::array<Client, kMaxClients> clients_{};
    std::array<uint8_t, kMaxFrameLength + 1> frameBuffer_{};
};

}  // namespace ets
