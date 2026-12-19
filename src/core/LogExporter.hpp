#pragma once
#include "LogRecord.hpp"
#include <vector>
#include <string>
#include <fstream>

class LogExporter {
public:
    static bool exportToCsv(
        const std::string& out_path,
        const std::vector<LogRecord>& records,
        const std::vector<size_t>& filtered_indices,
        size_t& exported_count) 
    {
        exported_count = 0;
        std::ofstream out(out_path, std::ios::binary);
        if (!out.is_open()) return false;

        
        out << "\xEF\xBB\xBF";
        out << "IP,Timestamp,Method,URL,StatusCode,BytesSent\n";

        for (size_t idx : filtered_indices) {
            if (idx >= records.size()) continue;
            const auto& r = records[idx];

            out << escapeCsv(r.ip) << ','
                << escapeCsv(r.timestamp) << ','
                << escapeCsv(r.method) << ','
                << escapeCsv(r.url) << ','
                << r.status_code << ','
                << r.bytes_sent << '\n';
            exported_count++;
        }

        return out.good();
    }

private:
    static std::string escapeCsv(const std::string& val) {
        if (val.find_first_of(",\"\r\n") == std::string::npos) {
            return val;
        }
        std::string escaped = "\"";
        for (char c : val) {
            if (c == '"') escaped += "\"\"";
            else escaped += c;
        }
        escaped += '"';
        return escaped;
    }
};
