#include "Router.h"
#include <iostream>
#include "Logger.h"

void Router::addRoute(const std::string& method, const std::string& path, Handler handler) {
    std::string key = makeRouteKey(method, path);
    routes_[key] = handler;
    std::cout << "Added route: " << method << " " << path << std::endl;
}

void Router::route(const std::string& method,
                   const std::string& path,
                   const Request& safe_req,
                   Response& res)
{
    logRequest("[ROUTER] " + method + " " + path);

    std::string key = makeRouteKey(method, path);
    logRequest("[Router] searching: " + key);

    auto it = routes_.find(key);

    if (it == routes_.end()) {
        logRequest("[Router]  --> NOT FOUND");
        res.status = 404;
        res.body   = R"({"error":"Not found"})";
        return;
    }

    logRequest("[ROUTER] Calling handler for: " + key);
    logRequest("[Router]  --> FOUND, calling handler");
    try {
        it->second(safe_req, res);
        logRequest("[ROUTER] Handler completed, status: " + std::to_string(res.status));
    } catch (const std::exception& e) {
        logRequest(std::string("[Router] Exception: ") + e.what());
        res.status = 500;
        res.body   = R"({"error":"Internal server error in handler"})";
    }
}

std::string Router::makeRouteKey(const std::string& method, const std::string& path) {
    return method + ":" + path;
}

