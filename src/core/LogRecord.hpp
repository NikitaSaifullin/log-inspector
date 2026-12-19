#pragma once
#include <string>
#include <cstdint>

struct LogRecord {
    std::string ip;
    std::string timestamp;
    std::string method;
    std::string url;
    int status_code = 0;
    uint64_t bytes_sent = 0;
};