#include "Server.h"
#include "Router.h"
#include "Logger.h"
#include <boost/asio/thread_pool.hpp>
#include <fstream>
#include <set>
#include <sstream>
#include <filesystem>

namespace fs = std::filesystem;

Server::Server(std::shared_ptr<Router> router,
               int port,
               std::string staticPath)
    : port_(port),
      acceptor_(ioc_, tcp::endpoint(boost::asio::ip::address_v4::any(), static_cast<unsigned short>(port))),
      router_(std::move(router)),
      running_(false),
      staticPath_(std::move(staticPath)) {}

Server::~Server() { stop(); }

void Server::start() {
    running_ = true;
    run();
}

void Server::stop() {
    running_ = false;
    acceptor_.close();
    ioc_.stop();
}

void Server::run() {
    logRequest("Server started on port " + std::to_string(port_));
    net::thread_pool pool{4};

    std::function<void(boost::system::error_code, tcp::socket)> onAccept;
    onAccept = [&](boost::system::error_code ec, tcp::socket socket) {
        if (!ec) {
            net::post(pool,
                      [this, s = std::move(socket)]() mutable {
                          handleSession(std::move(s));
                      });
        }
        if (running_) acceptor_.async_accept(onAccept);
    };

    acceptor_.async_accept(onAccept);
    ioc_.run();
    pool.join();
}

void Server::handleSession(tcp::socket socket) {
    try {
        beast::flat_buffer buffer;
        http::request<http::string_body> req;
        
        // Чтение запроса
        http::read(socket, buffer, req);

        // Логирование входящего запроса
        std::string request_log = "[REQUEST] " + std::string(req.method_string()) + 
                                 " " + std::string(req.target()) + 
                                 " HTTP/" + std::to_string(req.version() / 10) + 
                                 "." + std::to_string(req.version() % 10);
        logRequest(request_log);

        // Логирование заголовков запроса
        std::string headers_log = "[HEADERS_IN] ";
        for (const auto& header : req) {
            headers_log += std::string(header.name_string()) + ": " + 
                          std::string(header.value()) + "; ";
        }
        logRequest(headers_log);

        // Логирование тела запроса (если есть)
        if (!req.body().empty()) {
            logRequest("[BODY_IN] " + req.body().substr(0, 200) + 
                      (req.body().size() > 200 ? "..." : ""));
        }

        Response res;
        processRequest(req, res);

        // Обеспечиваем CORS headers
        res.headers["Access-Control-Allow-Origin"] = "*";
        res.headers["Access-Control-Allow-Methods"] = "GET, POST, PUT, DELETE, OPTIONS";
        res.headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization, X-Requested-With";
        res.headers["Access-Control-Allow-Credentials"] = "true";
        res.headers["Access-Control-Max-Age"] = "3600";

        // Логирование исходящего ответа
        std::string response_log = "[RESPONSE] Status: " + std::to_string(res.status) + 
                                  ", Body size: " + std::to_string(res.body.size());
        logRequest(response_log);

        // Логирование заголовков ответа
        std::string response_headers_log = "[HEADERS_OUT] ";
        for (const auto& [name, value] : res.headers) {
            response_headers_log += name + ": " + value + "; ";
        }
        logRequest(response_headers_log);

        // Логирование тела ответа (если есть)
        if (!res.body.empty()) {
            logRequest("[BODY_OUT] " + res.body.substr(0, 200) + 
                      (res.body.size() > 200 ? "..." : ""));
        }

        // Формирование HTTP ответа
        http::response<http::string_body> http_res;
        http_res.version(11);
        http_res.result(static_cast<http::status>(res.status));
        http_res.set(http::field::server, "RS_Gateway");

        // Установка заголовков
        for (const auto& [name, value] : res.headers) {
            http_res.set(name, value);
        }
        http_res.set(http::field::access_control_allow_origin, "*");
        http_res.set(http::field::access_control_allow_methods, "*");
        http_res.set(http::field::access_control_allow_headers, "*");
        http_res.set(http::field::access_control_allow_credentials, "true");
        http_res.set(http::field::access_control_max_age, "86400");
        http_res.set(http::field::access_control_expose_headers, "*");
/*
        // Добавляем стандартные CORS headers
        http_res.set(http::field::access_control_allow_origin, "*");
        http_res.set(http::field::access_control_allow_methods, "GET, POST, PUT, DELETE, OPTIONS");
        http_res.set(http::field::access_control_allow_headers, "Content-Type, Authorization");
*/
        http_res.body() = std::move(res.body);
        http_res.prepare_payload();

        // Отправка ответа
        http::write(socket, http_res);

        logRequest("[SESSION] Response sent successfully");

    } catch (const std::exception& e) {
        logRequest(std::string("[SESSION_ERROR] ") + e.what());
        
        // Попытка отправить ошибку клиенту
        try {
            http::response<http::string_body> res;
            res.version(11);
            res.result(http::status::internal_server_error);
            res.set(http::field::server, "RS_Gateway");
            res.set(http::field::content_type, "application/json");
            res.body() = R"({"error":"Internal server error"})";
            res.prepare_payload();
            http::write(socket, res);
        } catch (const std::exception& inner_e) {
            logRequest(std::string("[SESSION_ERROR_FATAL] ") + inner_e.what());
        }
    }

    // Graceful shutdown
    try {
        socket.shutdown(tcp::socket::shutdown_send);
    } catch (const std::exception& e) {
        logRequest(std::string("[SHUTDOWN_ERROR] ") + e.what());
    }
}

void Server::processRequest(const http::request<http::string_body>& req,
                            Response& res) {
    
    logRequest("[PROCESS] Starting request processing: " + 
               std::string(req.method_string()) + " " + std::string(req.target()));

    if (req.method() == http::verb::options) {
        logRequest("[CORS] Handling OPTIONS preflight request");
        res.status = 200;
        res.headers["Content-Type"] = "application/json";
        return;
    }

    const std::string target(req.target());

    // API routing
    if (target.rfind("/api/", 0) == 0) {
        logRequest("[API] Routing API request: " + target);
        
        Request safe_req;
        safe_req.method = std::string(req.method_string());
        safe_req.path = target;
        safe_req.body = req.body();
        
        for (const auto& h : req) {
            safe_req.headers[std::string(h.name_string())] = std::string(h.value());
        }

        router_->route(safe_req.method, safe_req.path, safe_req, res);
        res.headers["Content-Type"] = "application/json";
        
        logRequest("[API] Response status: " + std::to_string(res.status));
        return;
    }

    // Static file serving
    logRequest("[STATIC] Handling static request: " + target);
    std::string content = serveStaticFile(target);
    
    if (!content.empty()) {
        res.status = 200;
        res.body = std::move(content);
        res.headers["Content-Type"] = getMimeType(target);
        res.headers["Cache-Control"] = "public, max-age=3600";
        logRequest("[STATIC] File served successfully");
        return;
    }

    // Not found
    logRequest("[ERROR] Resource not found: " + target);
    res.status = 404;
    res.body = R"({"error":"Not found"})";
    res.headers["Content-Type"] = "application/json";
}

std::string Server::serveStaticFile(const std::string& path) const {
    logRequest("[STATIC] Trying to serve: " + path);
    try {
        fs::path safe = fs::absolute(staticPath_);
        fs::path file = safe / (path.empty() || path == "/" ? "index.html" : path.substr(1));
        file = fs::absolute(file).lexically_normal();
        
        logRequest("[STATIC] Looking for file: " + file.string());
        logRequest("[STATIC] Safe path: " + safe.string());
        
        // ЗАКОММЕНТИРУЙТЕ security check на время отладки:
        // if (file.string().rfind(safe.string(), 0) != 0) {
        //     logRequest("[STATIC] Security check failed: " + file.string() + " not in " + safe.string());
        //     return "";
        // }
        
        if (!fs::exists(file)) {
            logRequest("[STATIC] File not exists: " + file.string());
            return "";
        }
        
        if (!fs::is_regular_file(file)) {
            logRequest("[STATIC] Not a regular file: " + file.string());
            return "";
        }
        
        std::ifstream ifs(file, std::ios::binary);
        if (!ifs) {
            logRequest("[STATIC] Cannot open file: " + file.string());
            return "";
        }
        
        // Проверяем размер файла
        auto size = fs::file_size(file);
        logRequest("[STATIC] File size: " + std::to_string(size) + " bytes");
        
        std::ostringstream oss;
        oss << ifs.rdbuf();
        
        logRequest("[STATIC] Successfully served: " + path + " (" + std::to_string(oss.str().size()) + " bytes)");
        return oss.str();
        
    } catch (const std::exception& e) {
        logRequest(std::string("[STATIC] Exception: ") + e.what());
        return "";
    }
}

std::string Server::getMimeType(const std::string& path) const {
    const auto ext = fs::path(path).extension().string();
    static const std::unordered_map<std::string,std::string> tbl = {
        {".html","text/html; charset=utf-8"},
        {".htm","text/html; charset=utf-8"},
        {".js","application/javascript; charset=utf-8"},
        {".mjs","application/javascript; charset=utf-8"},
        {".css","text/css; charset=utf-8"},
        {".json","application/json; charset=utf-8"},
        {".png","image/png"},
        {".jpg","image/jpeg"},
        {".jpeg","image/jpeg"},
        {".gif","image/gif"},
        {".svg","image/svg+xml"},
        {".ico","image/x-icon"},
        {".txt","text/plain; charset=utf-8"},
        {".xml","application/xml; charset=utf-8"},
        {".pdf","application/pdf"},
        {".zip","application/zip"},
        {".woff","font/woff"},
        {".woff2","font/woff2"},
        {".ttf","font/ttf"},
        {".eot","application/vnd.ms-fontobject"}
    };
    auto it = tbl.find(ext);
    
    // Если расширение неизвестно, проверяем содержимое
    if (it == tbl.end()) {
        // Можно добавить дополнительную логику детекта по содержимому
        return "application/octet-stream";
    }
    
    return it->second;
}

