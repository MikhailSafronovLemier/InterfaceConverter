#pragma once
#include <string>


void initLogger(const std::string& logFilePrefix = "rs_gateway");

//запись строки в лог-файл + stdout
void logRequest(const std::string& line);