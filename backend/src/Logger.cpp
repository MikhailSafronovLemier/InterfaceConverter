#include "Logger.h"
#include <fstream>
#include <iostream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <filesystem>

namespace fs = std::filesystem;

static std::ofstream logFile;
static std::mutex    logMtx;
static std::string   logName;

void initLogger(const std::string& prefix) {
    std::lock_guard<std::mutex> lk(logMtx);
    if (logFile.is_open()) return;
    auto t = std::time(nullptr);
    std::ostringstream oss;
    oss << prefix << "_" << std::put_time(std::localtime(&t), "%Y%m%d") << ".log";
    logName = oss.str();
    logFile.open(logName, std::ios::app);
}

static void rotateIfNeeded() {
    if (!logFile.is_open()) return;
    auto size = logFile.tellp();
    if (size < 10'000'000) return;   // размер логов
    logFile.close();
    static int idx = 1;
    fs::rename(logName, logName + "." + std::to_string(idx));
    if (++idx > 3) idx = 1;
    logFile.open(logName, std::ios::trunc);
}

void logRequest(const std::string& line) {
    std::lock_guard<std::mutex> lk(logMtx);
    auto now = std::chrono::system_clock::now();
    auto t = std::chrono::system_clock::to_time_t(now);
    std::ostringstream oss;
    oss << "[" << std::put_time(std::localtime(&t), "%F %T") << "] " << line;
    std::string final = oss.str();
    std::cout << final << std::endl;
    if (logFile.is_open()) {
        logFile << final << std::endl;
        logFile.flush();
        rotateIfNeeded();
    }
}