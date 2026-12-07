#include "tci/TciServer.hpp"

#include <esp_log.h>
#include <lwip/sockets.h>

namespace ets {

namespace {

constexpr const char* kTag = "tci";

uint64_t nowMs() {
    return static_cast<uint64_t>(esp_timer_get_time() / 1000);
}

class WsOutput final : public ITciOutput {
public:
    WsOutput(httpd_handle_t server, int fd) : server_(server), fd_(fd) {}

    void send(const char* text, size_t length) override {
        httpd_ws_frame_t frame = {};
        frame.type = HTTPD_WS_TYPE_TEXT;
        frame.final = true;
        frame.payload = reinterpret_cast<uint8_t*>(const_cast<char*>(text));
        frame.len = length;
        if (httpd_ws_send_frame_async(server_, fd_, &frame) != ESP_OK) {
            ESP_LOGW(kTag, "send failed (fd %d)", fd_);
        }
    }

private:
    httpd_handle_t server_;
    int fd_;
};

}  // namespace

TciServer::~TciServer() {
    stop();
}

esp_err_t TciServer::start(uint16_t port, ITciSessionListener& listener) {
    if (server_ != nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    listener_ = &listener;
    for (Client& client : clients_) {
        client.fd = -1;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = port;
    config.stack_size = 6144;
    config.global_user_ctx = this;
    // Without a free function, httpd would call free() on global_user_ctx at stop.
    config.global_user_ctx_free_fn = &TciServer::noFree;
    config.open_fn = &TciServer::onSocketOpened;
    config.close_fn = &TciServer::onSocketClosed;

    esp_err_t err = httpd_start(&server_, &config);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "httpd_start failed: %s", esp_err_to_name(err));
        server_ = nullptr;
        listener_->onTciStatusChanged(TciServerStatus::Error, 0);
        return err;
    }

    httpd_uri_t uri = {};
    uri.uri = "/";
    uri.method = HTTP_GET;
    uri.handler = &TciServer::onWebSocket;
    uri.user_ctx = this;
    uri.is_websocket = true;
    err = httpd_register_uri_handler(server_, &uri);
    if (err == ESP_OK) {
        esp_timer_create_args_t timerArgs = {};
        timerArgs.callback = &TciServer::onTimer;
        timerArgs.arg = this;
        timerArgs.name = "tci_tick";
        err = esp_timer_create(&timerArgs, &timer_);
    }
    if (err == ESP_OK) {
        err = esp_timer_start_periodic(timer_, kTickPeriodUs);
    }
    if (err != ESP_OK) {
        stop();
        listener_->onTciStatusChanged(TciServerStatus::Error, 0);
        return err;
    }

    ESP_LOGI(kTag, "WebSocket server listening on port %u", static_cast<unsigned>(port));
    publishStatus();
    return ESP_OK;
}

void TciServer::stop() {
    if (timer_ != nullptr) {
        esp_timer_stop(timer_);
        esp_timer_delete(timer_);
        timer_ = nullptr;
    }
    if (server_ == nullptr) {
        return;
    }
    httpd_stop(server_);
    server_ = nullptr;
    for (Client& client : clients_) {
        client.fd = -1;
    }
    if (listener_ != nullptr) {
        listener_->onTciStatusChanged(TciServerStatus::Stopped, 0);
    }
}

TciServer::Client* TciServer::findClient(int fd) {
    for (Client& client : clients_) {
        if (client.fd == fd) {
            return &client;
        }
    }
    return nullptr;
}

uint8_t TciServer::clientCount() const {
    uint8_t count = 0;
    for (const Client& client : clients_) {
        count += client.fd >= 0 ? 1 : 0;
    }
    return count;
}

esp_err_t TciServer::onWebSocket(httpd_req_t* request) {
    auto* self = static_cast<TciServer*>(request->user_ctx);
    const int fd = httpd_req_to_sockfd(request);

    if (request->method == HTTP_GET) {
        Client* client = self->findClient(-1);
        if (client == nullptr) {
            ESP_LOGW(kTag, "too many clients, rejecting fd %d", fd);
            return ESP_FAIL;
        }
        client->fd = fd;
        ESP_LOGI(kTag, "client connected (fd %d)", fd);
        WsOutput out(self->server_, fd);
        client->session.onConnected(self->store_.snapshot(), out, nowMs());
        self->publishStatus();
        return ESP_OK;
    }

    httpd_ws_frame_t frame = {};
    esp_err_t err = httpd_ws_recv_frame(request, &frame, 0);
    if (err != ESP_OK) {
        return err;
    }
    if (frame.len > kMaxFrameLength) {
        ESP_LOGW(kTag, "frame too long (%u bytes), closing session", static_cast<unsigned>(frame.len));
        self->listener_->onTciProtocolError();
        return ESP_FAIL;
    }
    if (frame.len > 0) {
        frame.payload = self->frameBuffer_.data();
        err = httpd_ws_recv_frame(request, &frame, frame.len);
        if (err != ESP_OK) {
            return err;
        }
    }
    Client* client = self->findClient(fd);
    if (client == nullptr || (frame.type != HTTPD_WS_TYPE_TEXT && frame.type != HTTPD_WS_TYPE_CONTINUE)) {
        return ESP_OK;
    }
    WsOutput out(self->server_, fd);
    const TciInputResult result =
        client->session.onText(reinterpret_cast<const char*>(self->frameBuffer_.data()), frame.len,
                               self->store_.snapshot(), self->sink_, out);
    if (result == TciInputResult::ProtocolError) {
        ESP_LOGW(kTag, "command too long (fd %d)", fd);
        self->listener_->onTciProtocolError();
    }
    return ESP_OK;
}

esp_err_t TciServer::onSocketOpened(httpd_handle_t, int socket) {
    const int noDelay = 1;
    if (setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof(noDelay)) != 0) {
        ESP_LOGW(kTag, "TCP_NODELAY failed (fd %d)", socket);
    }
    return ESP_OK;
}

void TciServer::onSocketClosed(httpd_handle_t server, int socket) {
    auto* self = static_cast<TciServer*>(httpd_get_global_user_ctx(server));
    if (self != nullptr) {
        Client* client = self->findClient(socket);
        if (client != nullptr) {
            client->fd = -1;
            ESP_LOGI(kTag, "client disconnected (fd %d)", socket);
            if (self->listener_ != nullptr) {
                self->listener_->onTciClientDisconnected();
            }
            self->publishStatus();
        }
    }
    close(socket);
}

void TciServer::onTimer(void* context) {
    auto* self = static_cast<TciServer*>(context);
    if (self->server_ == nullptr || self->tickPending_.exchange(true)) {
        return;
    }
    if (httpd_queue_work(self->server_, &TciServer::onTickWork, self) != ESP_OK) {
        self->tickPending_ = false;
    }
}

void TciServer::onTickWork(void* context) {
    auto* self = static_cast<TciServer*>(context);
    self->tickPending_ = false;
    if (self->clientCount() == 0) {
        return;
    }
    const SystemSnapshot snapshot = self->store_.snapshot();
    const uint64_t now = nowMs();
    for (Client& client : self->clients_) {
        if (client.fd >= 0) {
            WsOutput out(self->server_, client.fd);
            client.session.onTick(snapshot, out, now);
        }
    }
}

void TciServer::publishStatus() {
    if (listener_ == nullptr) {
        return;
    }
    const uint8_t clients = clientCount();
    listener_->onTciStatusChanged(
        clients > 0 ? TciServerStatus::ClientConnected : TciServerStatus::Listening, clients);
}

}  // namespace ets
