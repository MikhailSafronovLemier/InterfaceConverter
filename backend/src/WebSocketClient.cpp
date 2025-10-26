#include "WebSocketClient.h"
#include "Logger.h"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <sstream>
#include <regex>

static void parseUrl(const std::string& url,
                     std::string& host, uint16_t& port, std::string& path)
{
    // ws://host:port/path
    static const std::regex re(R"(wss?://([^:/]+)(:([0-9]+))?(/.*)?)");
    std::smatch m;
    if (!std::regex_match(url, m, re))
        throw std::runtime_error("Bad websocket URL: " + url);

    host = m[1].str();
    port = m[3].length() ? static_cast<uint16_t>(std::stoi(m[3].str())) : 80;
    path = m[4].length() ? m[4].str() : "/";
}

void WebSocketClient::log(const std::string& msg, const std::string& lvl)
{
    auto t = std::time(nullptr);
    std::ostringstream oss;
    oss << "[" << std::put_time(std::localtime(&t), "%F %T")
        << "] [" << lvl << "] WebSocket: " << msg;
    logRequest(oss.str());
}

WebSocketClient::WebSocketClient(const std::string& url)
{
    parseUrl(url, host_, port_, path_);
}

WebSocketClient::~WebSocketClient() { disconnect(); }

bool WebSocketClient::connect()
{
    if (mockMode_) {
        connected_ = true;
        log("MOCK: connected");
        return true;
    }
    try {
        log("Connecting to " + host_ + ":" + std::to_string(port_) + path_);
        tcp::resolver resolver(ioc_);
        auto endpoints = resolver.resolve(host_, std::to_string(port_));
        auto ep = net::connect(ws_.next_layer(), endpoints);

        std::string hostport = host_ + ':' + std::to_string(ep.port());
        ws_.handshake(hostport, path_);
        connected_ = true;
        log("Connected OK");

        // УДАЛЕНО: любые тестовые пинги, keep-alive и логика переподключений (их и не было)

        return true;
    } catch (const std::exception& e) {
        log("FATAL connect failed: " + std::string(e.what()), "ERROR");
        connected_ = false;
        // Немедленно завершаем процесс — запрещены ретраи
        std::terminate();
    }
}

void WebSocketClient::disconnect()
{
    connected_ = false;
    // на случай, если в заголовке остались поля таймера/потока — корректно их гасим:
    reconnectTimer_.cancel();
    if (ws_.is_open()) {
        try { ws_.close(websocket::close_code::normal); } catch (...) {}
    }
    ioc_.stop();
    if (ioThread_.joinable()) ioThread_.join();
}

std::string WebSocketClient::sendSync(const std::string& message)
{
    if (mockMode_) return R"({"success":true,"mock":true})";
    if (!connected_) throw std::runtime_error("WebSocket not connected");

    ws_.write(net::buffer(message));
    buffer_.clear();
    ws_.read(buffer_);
    return beast::buffers_to_string(buffer_.data());
}

bool WebSocketClient::send(const std::string& message, MessageHandler handler)
{
    if (mockMode_) {
        if (handler) handler(R"({"success":true,"mock":true})");
        return true;
    }
    if (!connected_) return false;

    ws_.async_write(net::buffer(message),
        [this, handler](beast::error_code ec, size_t) {
            if (ec) { connected_ = false; return; }
            if (handler) messageHandler_ = handler;
        });
    return true;
}
